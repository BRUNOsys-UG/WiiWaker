// SPDX-License-Identifier: GPL-3.0-only
// BRUNOsys — WiiWaker, derived from Benedikt Hübschen's SwitchWaker.
#include <Arduino.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <DNSServer.h>
#include <atomic>
#include "portal_ui.h"
#include "wii_radio.h"

extern "C" {
#if __has_include("esp32-hal-alloc-bt-classic-mem.h")
#include "esp32-hal-alloc-bt-classic-mem.h"
#elif __has_include("esp32-hal-bt-mem.h")
#include "esp32-hal-bt-mem.h"
#else
bool btClassicInUse(void) { return true; }
#endif
#include "esp_bt.h"
#include "esp_err.h"
#include "esp_mac.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
}
static const char *kApSsid="WiiWaker";
static const char *kApPassword="wiipower";
static Preferences g_prefs;
static WebServer g_server(80);
static DNSServer g_dns;
static bool g_ap_mode=false,g_storage_ready=false,g_radio_started=false;
enum class ResetMode {None,Factory};
static ResetMode g_reset_mode=ResetMode::None;
static uint32_t g_reset_at=0;
static bool resetPending(){return g_reset_mode!=ResetMode::None;}
static void restartForNetwork(){ESP.restart();}

static bool saveBond(const wii::Bond &b) {
  if(!g_storage_ready)return false;
  if(!b.valid())return !g_prefs.isKey("wii_bond")||g_prefs.remove("wii_bond");
  return g_prefs.putBytes("wii_bond",&b,sizeof(b))==sizeof(b);
}
static wii::Radio g_radio(saveBond);
static bool controllerBusy(){return g_radio_started&&g_radio.busy();}
static const char *requestPower(){return g_radio_started?g_radio.power(millis()):"Bluetooth unavailable";}
static const char *requestPowerOff(){return g_radio_started?g_radio.powerOff(millis()):"Bluetooth unavailable";}
static const char *requestWakeA(uint32_t delay){return g_radio_started?g_radio.power(millis(),true,delay):"Bluetooth unavailable";}
static const char *requestPressA(){return g_radio_started?g_radio.pressA(millis()):"Bluetooth unavailable";}
static String hostText(){
  if(!g_radio.paired())return "";
  auto a=g_radio.bond().address;
  char b[18];snprintf(b,sizeof(b),"%02X:%02X:%02X:%02X:%02X:%02X",a[5],a[4],a[3],a[2],a[1],a[0]);return b;
}
static String controllerStatusJson(){
  String s=String("{\"paired\":")+(g_radio.paired()?"true":"false")+",\"connected\":"+(g_radio.connected()?"true":"false")+
    ",\"busy\":"+(controllerBusy()?"true":"false")+",\"actionBusy\":"+(g_radio.actionBusy()?"true":"false")+
    ",\"actionPending\":"+(g_radio.actionPending()?"true":"false")+",\"bluetoothReady\":"+(g_radio_started&&g_radio.ready()?"true":"false")+
    ",\"activity\":\""+(g_radio_started?g_radio.status():"Bluetooth unavailable")+"\",\"consolePower\":\""+g_radio.consolePower()+"\",\"host\":\""+hostText()+"\",\"powerProbe\":{";
  s+=String("\"result\":\"")+g_radio.probeResult()+"\",\"active\":"+(g_radio.probeActive()?"true":"false")+",\"background\":"+(g_radio.probeBackground()?"true":"false")+
    ",\"acl\":"+(g_radio.probeAcl()?"true":"false")+",\"hostSignal\":"+(g_radio.probeHostSignal()?"true":"false")+
    ",\"hciStatus\":"+String(uint32_t(g_radio.probeHciStatus()))+",\"disconnectReason\":"+String(uint32_t(g_radio.probeDisconnectReason()))+"}}";
  return s;
}
static String numberField(const char *label,const char *name,uint32_t value,uint32_t low,uint32_t high){
  return String("<label>")+label+"<input type='number' name='"+name+"' value='"+String(value)+"' min='"+String(low)+"' max='"+String(high)+"' required></label>";
}
static bool readSetting(const char *name,uint32_t low,uint32_t high,uint32_t &out){
  if(!g_server.hasArg(name))return false;
  const String s=g_server.arg(name);if(!s.length()||s.length()>10)return false;
  uint64_t n=0;for(size_t i=0;i<s.length();++i){if(s[i]<'0'||s[i]>'9')return false;n=n*10+uint32_t(s[i]-'0');if(n>high)return false;}
  if(n<low)return false;
  out=uint32_t(n);return true;
}
static void redirectRoot(){
  if(g_server.hasArg("_ui")){g_server.send(200,"application/json","{}");return;}
  g_server.sendHeader("Location","/");g_server.send(303,"text/plain","");
}
#include "network_service.h"

// VHCI callback runs in the Bluetooth task. Bound the queue, signal overflow
// and transfer ownership of every protocol event to the Arduino loop.
struct RxPacket{uint16_t size;uint8_t bytes[1100];};
static QueueHandle_t g_rx=nullptr;
static std::atomic<bool> g_rx_overflow{false};
static void sendAvailable(){}
static int receivePacket(uint8_t *data,uint16_t size){
  if(!g_rx||size>sizeof(RxPacket::bytes)){g_rx_overflow.store(true);return 0;}
  RxPacket p{};p.size=size;memcpy(p.bytes,data,size);
  if(xQueueSend(g_rx,&p,0)!=pdTRUE)g_rx_overflow.store(true);
  return 0;
}
static const esp_vhci_host_callback_t kCallbacks={sendAvailable,receivePacket};
static bool btOk(const char *step,esp_err_t err){
  if(err==ESP_OK)return true;
  Serial.printf("Bluetooth %s: %s\n",step,esp_err_to_name(err));return false;
}
static bool startRadio(){
  if(!g_storage_ready)return false;
  g_rx=xQueueCreate(24,sizeof(RxPacket));if(!g_rx)return false;
  esp_bt_controller_config_t cfg=BT_CONTROLLER_INIT_CONFIG_DEFAULT();
  auto status=esp_bt_controller_get_status();
  if(status==ESP_BT_CONTROLLER_STATUS_IDLE&&!btOk("controller init",esp_bt_controller_init(&cfg)))return false;
  if(esp_bt_controller_get_status()==ESP_BT_CONTROLLER_STATUS_INITED&&!btOk("controller enable",esp_bt_controller_enable(ESP_BT_MODE_CLASSIC_BT)))return false;
  if(esp_bt_controller_get_status()!=ESP_BT_CONTROLLER_STATUS_ENABLED||!btOk("VHCI registration",esp_vhci_host_register_callback(&kCallbacks)))return false;
  wii::Bond b{};
  if(g_prefs.getBytesLength("wii_bond")!=sizeof(b)||g_prefs.getBytes("wii_bond",&b,sizeof(b))!=sizeof(b)||!b.valid())b=wii::Bond{};
  g_radio.begin(b,millis());return true;
}
static void serviceRadio(){
  if(!g_radio_started)return;
  if(g_rx_overflow.exchange(false))g_radio.transportFailed();
  RxPacket p{};
  for(unsigned i=0;i<24&&xQueueReceive(g_rx,&p,0)==pdTRUE;++i){
    // Report failed HCI operations without dumping PINs, keys or packet payloads.
    if(p.size>=7&&p.bytes[0]==4&&p.bytes[1]==0x0e&&p.bytes[6])
      Serial.printf("HCI completion error: opcode=0x%04X status=0x%02X\n",wii::le16(p.bytes+4),p.bytes[6]);
    if(p.size>=7&&p.bytes[0]==4&&p.bytes[1]==0x0f&&p.bytes[3])
      Serial.printf("HCI command error: opcode=0x%04X status=0x%02X\n",wii::le16(p.bytes+5),p.bytes[3]);
    g_radio.input(p.bytes,p.size,millis());
  }
  g_radio.tick(millis());
  for(unsigned i=0;i<8&&esp_vhci_host_check_send_available();++i){
    wii::Bytes frame;if(!g_radio.next(frame))break;
    esp_vhci_host_send_packet(frame.data(),uint16_t(frame.size()));
  }
  static const char *last=nullptr;
  if(last!=g_radio.status()){last=g_radio.status();Serial.printf("Bluetooth: %s\n",last);}
  static const char *lastPower=nullptr;
  if(lastPower!=g_radio.consolePower()){lastPower=g_radio.consolePower();Serial.printf("Console power: %s\n",lastPower);}
  static bool probeWasActive=false;
  if(probeWasActive&&!g_radio.probeActive())
    Serial.printf("Power probe: result=%s acl=%u hostSignal=%u hci=0x%02X disconnect=0x%02X\n",
      g_radio.probeResult(),unsigned(g_radio.probeAcl()),unsigned(g_radio.probeHostSignal()),
      unsigned(g_radio.probeHciStatus()),unsigned(g_radio.probeDisconnectReason()));
  probeWasActive=g_radio.probeActive();
}
static bool blocked(){return resetPending()||g_apply_network||controllerBusy();}
static bool actionBlocked(){return resetPending()||g_apply_network||g_radio.actionBusy();}
static void accepted(const char *result){
  if(strcmp(result,"accepted")){g_server.send(409,"text/plain",result);return;}redirectRoot();
}
static void handleRoot(){
  String page=kPortalHead;
  page+=kPortalControls;
  page+=networkHtml();
  page+=kPortalEnd;
  g_server.sendHeader("Cache-Control","no-store");g_server.send(200,"text/html; charset=utf-8",page);
}
static void handleStatus(){
  String s=controllerStatusJson();s.remove(s.length()-1);
  s+=String(",\"mode\":\"")+networkMode()+"\",\"ip\":\""+networkIp()+"\""+networkStatusJson()+"}";
  g_server.sendHeader("Cache-Control","no-store");g_server.send(200,"application/json",s);
}
static void handlePower(){accepted(executeNetworkAction(NetworkAction::Power));}
static void handlePowerOff(){accepted(executeNetworkAction(NetworkAction::PowerOff));}
static void handlePressA(){
  if(actionBlocked()||!g_radio_started){g_server.send(409,"text/plain","Bluetooth or network operation active");return;}
  accepted(executeNetworkAction(NetworkAction::PressA));
}
static void handleWakeA(){
  if(actionBlocked()||!g_radio_started){g_server.send(409,"text/plain","Bluetooth or network operation active");return;}
  uint32_t delay=kDefaultWakeADelayMs;
  if(g_server.hasArg("delay")&&!readSetting("delay",1000,30000,delay)){g_server.send(400,"text/plain","Invalid delay");return;}
  accepted(executeNetworkAction(NetworkAction::WakeA,delay));
}
static void handlePowerProbe(){
  if(blocked()||!g_radio_started){g_server.send(409,"text/plain","Bluetooth or network operation active");return;}
  accepted(g_radio.probe(millis()));
}
static void handlePair(){
  if(blocked()||!g_radio_started){g_server.send(409,"text/plain","Bluetooth or network operation active");return;}
  accepted(g_radio.pair(millis()));
}
static bool confirmReset(){
  if(g_server.arg("confirm")!="yes"){g_server.send(400,"text/plain","Confirmation required");return false;}
  if(blocked()){g_server.send(409,"text/plain","Operation active; retry shortly");return false;}
  return true;
}
static void handleRepair(){
  if(!confirmReset())return;
  if(!g_radio.forget()){g_server.send(500,"text/plain","Could not remove pairing");return;}
  redirectRoot();
}
static void handleFactoryReset(){
  if(!confirmReset())return;
  if(!g_storage_ready){g_server.send(500,"text/plain","Settings storage unavailable");return;}
  g_reset_mode=ResetMode::Factory;g_reset_at=millis();
  g_server.send(200,"application/json","{\"restart\":true,\"message\":\"Factory reset requested. Join WiiWaker setup Wi-Fi after restart.\",\"url\":\"http://192.168.4.1/\"}");
}
static void serviceReset(){
  if(!resetPending()||millis()-g_reset_at<1500)return;
  stopMqtt();
  if(!g_prefs.clear()){
    Serial.println("Factory reset failed: NVS clear refused");g_reset_mode=ResetMode::None;return;
  }
  ESP.restart();
}
static void startHttp(){
  g_server.on("/",HTTP_GET,handleRoot);
  g_server.on("/status",HTTP_GET,handleStatus);
  g_server.on("/power",HTTP_POST,handlePower);
  g_server.on("/power/toggle",HTTP_POST,handlePower);
  g_server.on("/power/off",HTTP_POST,handlePowerOff);
  g_server.on("/power/wake-a",HTTP_POST,handleWakeA);
  g_server.on("/press-a",HTTP_POST,handlePressA);
  g_server.on("/power/status",HTTP_GET,handleStatus);
  g_server.on("/power/probe",HTTP_POST,handlePowerProbe);
  g_server.on("/pair",HTTP_POST,handlePair);
  g_server.on("/repair",HTTP_POST,handleRepair);
  g_server.on("/factory-reset",HTTP_POST,handleFactoryReset);
  g_server.on("/network",HTTP_POST,handleNetworkSettings);
  g_server.onNotFound([](){
    if(g_ap_mode&&g_server.method()==HTTP_GET){
      g_server.sendHeader("Location","http://192.168.4.1/");g_server.send(302,"text/plain","");
    }else g_server.send(404,"text/plain","Not found");
  });
  g_server.begin();
}
void setup(){
  Serial.begin(115200);
  g_storage_ready=g_prefs.begin("wiiwaker",false);
  g_radio_started=startRadio();
  Serial.println(g_radio_started?"WiiWaker: initializing Bluetooth":"WiiWaker: Bluetooth unavailable; Wi-Fi diagnostics active");
  startWifi();startHttp();
}
void loop(){
  serviceRadio();if(g_ap_mode)g_dns.processNextRequest();g_server.handleClient();serviceNetwork();serviceReset();
  if(g_radio_started&&!resetPending()&&!g_apply_network)g_radio.monitorPower(millis());
  delay(2);
}
