#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <string>
#include <map>
#include <vector>
#include <algorithm>
// Compile the actual network module using host-side doubles for device APIs.
class String {
  std::string s;
public:
  String()=default; String(const char* x):s(x){} String(std::string x):s(std::move(x)){}
  const char *c_str()const{return s.c_str();} size_t length()const{return s.size();} bool isEmpty()const{return s.empty();}
  void replace(const char* a,const char*b){size_t p=0;while((p=s.find(a,p))!=std::string::npos){s.replace(p,std::strlen(a),b);p+=std::strlen(b);}}
  friend String operator+(const String&a,const String&b){return String(a.s+b.s);} String&operator+=(const String&b){s+=b.s;return *this;}
  friend bool operator!=(const String&a,const String&b){return a.s!=b.s;} friend bool operator==(const String&a,const String&b){return a.s==b.s;}
};
uint32_t t=0; uint32_t millis(){return t;}
constexpr int WIFI_AP=1,WIFI_STA=2,WIFI_MODE_NULL=0,WL_CONNECTED=3;
struct IP {const char* text;String toString(){return text;}};
struct Wifi {int current=0,status_code=0;bool ap=false,persist=true;std::string name,ssid;
  void persistent(bool x){persist=x;} bool mode(int x){current=x;if(x!=WIFI_AP)ap=false;if(x!=WIFI_STA)status_code=0;return true;}
  bool softAP(const char*,const char*){assert(current==WIFI_AP);ap=true;return true;} bool softAPdisconnect(bool){ap=false;return true;}
  IP softAPIP(){return {"192.168.4.1"};} IP localIP(){return {"192.168.1.50"};} int status(){return status_code;}
  bool setHostname(const char*x){assert(current==WIFI_MODE_NULL);name=x;return true;} void setAutoReconnect(bool){}
  int begin(const char*x,const char*){assert(current==WIFI_STA&&!ap);ssid=x;return 0;}
} WiFi;
struct DNS {bool active=false;void stop(){active=false;} void start(int,const char*,IP){assert(WiFi.ap);active=true;}}g_dns;
bool g_ap_mode=false,reset=false,busy=false,backgroundProbe=false;
const char*kApSsid="WiiWaker",*kApPassword="wiipower";
struct Log {template<class...T>void printf(const char*,T...){}void println(const char*){}} Serial;
struct Prefs {std::vector<uint8_t> buf;size_t getBytesLength(const char*){return buf.size();}size_t getBytes(const char*,void*p,size_t n){if(n!=buf.size())return 0;memcpy(p,buf.data(),n);return n;} size_t putBytes(const char*,const void*p,size_t n){auto*b=static_cast<const uint8_t*>(p);buf.assign(b,b+n);return n;}}g_prefs;
struct Server {std::map<std::string,String> args;int code=0;String response;bool hasArg(const char*k){return args.count(k);}String arg(const char*k){return args[k];}void send(int c,const char*,const String&s){code=c;response=s;}}g_server;
String numberField(const char*,const char*,uint32_t,uint32_t,uint32_t){return "number";}
bool readSetting(const char*,uint32_t,uint32_t,uint32_t&out){out=1883;return true;}
void redirectRoot(){g_server.code=303;}
bool resetPending(){return reset;}bool controllerBusy(){return busy||backgroundProbe;}
enum class ResetMode{None,Factory}; ResetMode g_reset_mode=ResetMode::None;
int powers=0,powerOffs=0,wakeAs=0,pressAs=0;
uint32_t lastWakeDelay=0;
const char* requestPower(){if(busy)return "busy";++powers;return "accepted";}
const char* requestPowerOff(){if(busy)return "busy";++powerOffs;return "accepted";}
const char* requestWakeA(uint32_t delay){if(busy)return "busy";++wakeAs;lastWakeDelay=delay;return "accepted";}
const char* requestPressA(){if(busy)return "busy";++pressAs;return "accepted";}
String controllerStatusJson(){return "{}";}
constexpr int ESP_MAC_BT=0;
int esp_read_mac(uint8_t*p,int){for(int i=0;i<6;i++)p[i]=static_cast<uint8_t>(i+1);return 0;}
#include "../portal_ui.h"
int restarts=0;void restartForNetwork(){++restarts;}
#include "../network_service.h"
void advance(uint32_t ms){t+=ms;serviceNetwork();}
void reboot(){assert(g_network_reboot&&g_apply_network);g_apply_network=false;g_network_reboot=false;g_network=NetworkConfig{};g_network_pending=NetworkConfig{};startWifi();}
void form(const char*mode,bool mqtt,bool discovery){g_server.args={{"mode",mode},{"ssid","home"},{"hostname","wiiwaker"},{"broker","broker.local"},{"username","client"},{"wifi_password","12345678"},{"mqtt_password","secret"}};if(mqtt)g_server.args["mqtt"]="on";if(discovery)g_server.args["discovery"]="on";g_server.args["_ui"]="1";handleNetworkSettings();assert(g_server.code==200);assert(std::string(g_server.response.c_str()).find(g_network_reboot?"\"restart\":true":"\"restart\":false")!=std::string::npos);}
void event(int id,const char*topic="",const char*data="",bool retained=false,bool dup=false){esp_mqtt_event_t e{g_mqtt,topic,data,static_cast<int>(strlen(topic)),static_cast<int>(strlen(data)),static_cast<int>(strlen(data)),0,retained,dup};mqttEvent(nullptr,nullptr,id,&e);}
int main(){
  startWifi();assert(g_ap_mode&&WiFi.ap&&g_dns.active&&!client_started&&!WiFi.persist);
  assert(networkMode()==std::string("ap"));assert(networkIp()=="192.168.4.1");assert(std::string(networkStatusJson().c_str()).find("mqttEnabled\":false")!=std::string::npos);form("sta",false,false);advance(1199);assert(restarts==0&&WiFi.ap);advance(1);assert(restarts==1);reboot();assert(WiFi.current==WIFI_STA&&!WiFi.ap&&!g_dns.active&&!g_ap_mode&&!client_started);
  advance(30000);assert(g_ap_mode&&g_dns.active&&g_network_fallback&&g_network.sta);
  form("sta",true,true);advance(1200);assert(restarts==2);reboot();WiFi.status_code=WL_CONNECTED;advance(5000);assert(MDNS.active&&client_started&&!g_dns.active);
  event(MQTT_EVENT_CONNECTED);advance(5);assert(g_mqtt_online.load()&&subscriptions.size()==2);assert(publications.size()>=2);
  // Check exact, stable discovery topics, unique IDs, payloads and symbols.
  const std::string device=g_device_id.c_str(),command=g_command_topic.c_str();
  auto checkButton=[&](const std::string&id,const std::string&name,const std::string&icon){
    const auto key=device+"_"+id;
    const auto topic="homeassistant/button/"+key+"/config";
    assert(std::any_of(publications.begin(),publications.end(),[&](const auto&p){
      return p.topic==topic&&p.retain&&
        p.payload.find("\"unique_id\":\""+key+"\"")!=std::string::npos&&
        p.payload.find("\"name\":\""+name+"\"")!=std::string::npos&&
        p.payload.find("\"icon\":\""+icon+"\"")!=std::string::npos&&
        p.payload.find("\"command_topic\":\""+command+"\"")!=std::string::npos&&
        p.payload.find("\"payload_press\":\""+id+"\"")!=std::string::npos&&
        p.payload.find("\"retain\":false")!=std::string::npos&&
        p.payload.find("\"identifiers\":[\""+device+"\"]")!=std::string::npos;
    }));
  };
  auto checkDiscovery=[&](){
    checkButton("power","Power On","mdi:power");
    checkButton("power_off","Standby","mdi:power-standby");
    checkButton("wake_a","Wake + A","mdi:play-circle-outline");
    checkButton("press_a","Press A","mdi:alpha-a-circle-outline");
    assert(std::count_if(publications.begin(),publications.end(),[](const auto&p){return p.topic.find("homeassistant/button/")==0;})==4);
    assert(std::any_of(publications.begin(),publications.end(),[&](const auto&p){
      return p.topic=="homeassistant/sensor/"+device+"_console_power/config"&&p.retain&&
        p.payload.find("\"icon\":\"mdi:power-plug-outline\"")!=std::string::npos&&
        p.payload.find("{{ value_json.consolePower }}")!=std::string::npos&&
        p.payload.find("\"state_topic\":\""+std::string(g_topic.c_str())+"/status\"")!=std::string::npos;
    }));
  };
  checkDiscovery();
  assert(powers==0&&powerOffs==0&&wakeAs==0&&pressAs==0);
  // HA's birth message reannounces all five entities without issuing commands.
  publications.clear();event(MQTT_EVENT_DATA,"homeassistant/status","online");advance(5);
  checkDiscovery();
  assert(powers==0&&powerOffs==0&&wakeAs==0&&pressAs==0);
  struct Expected {const char* payload;int* count;};
  for(auto a: {Expected{"power",&powers}, Expected{"power_off",&powerOffs},
              Expected{"wake_a",&wakeAs}, Expected{"press_a",&pressAs}}) {
    event(MQTT_EVENT_DATA,command.c_str(),a.payload,true);advance(5);assert(*a.count==0);
    event(MQTT_EVENT_DATA,command.c_str(),a.payload,false,true);advance(5);assert(*a.count==0);
    // Incomplete MQTT frames cannot enqueue a command.
    const auto len=static_cast<int>(std::strlen(a.payload));
    esp_mqtt_event_t fragment{g_mqtt,command.c_str(),a.payload,static_cast<int>(command.size()),len-1,len,0,false,false};
    mqttEvent(nullptr,nullptr,MQTT_EVENT_DATA,&fragment);advance(5);assert(*a.count==0);
    event(MQTT_EVENT_DATA,command.c_str(),a.payload);
    assert(*a.count==0); // MQTT task queues only; no radio operation here.
    advance(5);assert(*a.count==1);
    assert(publications.back().topic==std::string(g_topic.c_str())+"/result"&&publications.back().payload=="accepted"&&!publications.back().retain);
    busy=true;event(MQTT_EVENT_DATA,command.c_str(),a.payload);advance(5);assert(*a.count==1);busy=false;
    assert(publications.back().topic==std::string(g_topic.c_str())+"/result"&&publications.back().payload=="busy");
  }
  assert(powers==1&&powerOffs==1&&wakeAs==1&&pressAs==1&&lastWakeDelay==5000);
  // The actual radio enforces one pending command during an ACL-only probe.
  // Verify the network layer does not prematurely block either new action.
  backgroundProbe=true;event(MQTT_EVENT_DATA,command.c_str(),"wake_a");advance(5);assert(wakeAs==2);
  event(MQTT_EVENT_DATA,command.c_str(),"press_a");advance(5);assert(pressAs==2);backgroundProbe=false;
  // Delay supplied by HTTP is passed through the same dispatcher.
  assert(std::string(executeNetworkAction(NetworkAction::WakeA,7200))=="accepted"&&lastWakeDelay==7200&&wakeAs==3);
  assert(std::string(executeNetworkAction(NetworkAction::None))=="unknown-command");
  event(MQTT_EVENT_DATA,command.c_str(),"standby");advance(5);
  assert(powers==1&&powerOffs==1&&wakeAs==3&&pressAs==2);
  auto checkRemoval=[&](){
    for(const char*id:{"power","power_off","wake_a","press_a"}) {
      const auto topic="homeassistant/button/"+device+"_"+id+"/config";
      assert(std::any_of(publications.begin(),publications.end(),[&](const auto&p){return p.topic==topic&&p.payload.empty()&&p.retain;}));
    }
    assert(std::any_of(publications.begin(),publications.end(),[&](const auto&p){return p.topic=="homeassistant/sensor/"+device+"_console_power/config"&&p.payload.empty()&&p.retain;}));
  };
  // Factory reset and disabling discovery remove *every* retained config.
  publications.clear();reset=true;g_reset_mode=ResetMode::Factory;advance(5);checkRemoval();
  assert(std::string(executeNetworkAction(NetworkAction::WakeA))=="busy");
  assert(std::string(executeNetworkAction(NetworkAction::PressA))=="busy");
  reset=false;g_reset_mode=ResetMode::None;publications.clear();
  form("sta",false,false);assert(std::string(executeNetworkAction(NetworkAction::WakeA))=="busy");
  assert(std::string(executeNetworkAction(NetworkAction::PressA))=="busy");advance(1200);
  assert(restarts==2);assert(!client_started&&MDNS.active&&!g_dns.active);checkRemoval();
  WiFi.status_code=0;advance(1);advance(30000);assert(g_ap_mode&&g_dns.active&&!MDNS.active);
  form("ap",true,true);advance(1200);assert(restarts==3);reboot();advance(5000);assert(g_ap_mode&&g_dns.active&&!client_started);
  assert(std::string(networkHtml().c_str()).find("secret")==std::string::npos);
  assert(std::string(networkHtml().c_str()).find("12345678")==std::string::npos);
  std::puts("PASS: actual network module with mocked device APIs: AP/STA exclusivity, delayed restart, saved settings reload, fallback, optional MQTT, four discovered buttons and icons, measured sensor, rediscovery, dispatch/filtering, removal, password redaction");
  delete g_mqtt_queue;
}
