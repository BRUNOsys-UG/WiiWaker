#include "../wii_radio.h"
#include <cassert>
#include <cstdio>
using namespace wii;

struct Fixture {
  Bond saved{};
  unsigned writes=0;
  Radio radio{[&](const Bond&b){saved=b;++writes;return true;}};
  uint32_t now=0;
  Address console{0x66,0x55,0x44,0x33,0x22,0x11};
  static constexpr uint16_t handle=0x44;
  void ev(uint8_t event,const Bytes &payload) {
    Bytes b{4,event,uint8_t(payload.size())};append(b,payload);radio.input(b.data(),b.size(),now);
  }
  void complete(uint16_t op,uint8_t status=0) {
    Bytes b{1};le(b,op);b.push_back(status);
    if(op==0x1005)append(b,{0xfd,0x03,0xb4,0x08,0x00,0x08,0x00});
    if(op==0x0408)append(b,Bytes(console.begin(),console.end()));
    ev(0x0e,b);
  }
  void status(uint16_t op,uint8_t err=0){Bytes b{err,1};le(b,op);ev(0x0f,b);}
  Bytes takeCmd(uint16_t expected){
    Bytes b;assert(radio.next(b)&&b[0]==1&&le16(b.data()+1)==expected);return b;
  }
  void drainAcl(){
    Bytes b;unsigned n=0;
    while(radio.next(b)) {
      assert(b[0]==2);++n;
      Bytes p{1};le(p,handle);le(p,1);ev(0x13,p);
      assert(n<100);
    }
  }
  void init(const Bond &b={}){
    radio.begin(b,now);
    for(auto op:{0x0c03,0x0c01,0x0c13,0x0c24,0x0c18,0x0c1a,0x0c3a,0x0c20,0x1005}){
      takeCmd(uint16_t(op));complete(uint16_t(op));
    }
    assert(radio.ready()&&!radio.busy());Bytes f;assert(!radio.next(f)); // no boot power
  }
  void incoming(const Address &a,uint32_t cod=0x448) {
    Bytes p(a.begin(),a.end());append(p,{uint8_t(cod),uint8_t(cod>>8),uint8_t(cod>>16),1});ev(4,p);
  }
  void connected(const Address &a,uint8_t err=0){
    Bytes p{err};le(p,handle);p.insert(p.end(),a.begin(),a.end());append(p,{1,0});ev(3,p);
  }
  void disconnected(uint8_t reason=0x16){Bytes p{0};le(p,handle);p.push_back(reason);ev(5,p);}
  void acl(uint16_t cid,const Bytes &payload){auto b=l2capPacket(handle,cid,payload);radio.input(b.data(),b.size(),now);}
  // Initial reconnect is the same for Press A, Wake + A and Power Off.
  void startHid(const Bond &bond) {
    assert(takeCmd(0x0405)==createConnection(console));status(0x0405);
    connected(console);takeCmd(0x0411);status(0x0411);
    ev(0x17,Bytes(console.begin(),console.end()));assert(takeCmd(0x040b)==keyReply(bond));complete(0x040b);
    ev(6,{0,0x44,0});drainAcl();
  }
  void configureHid(bool controlReady=true) {
    acl(1,signal(3,1,{0x61,0,0x41,0,0,0,0,0}));drainAcl();
    acl(1,signal(3,3,{0x62,0,0x42,0,0,0,0,0}));drainAcl();
    if(controlReady)configureControl();
    acl(1,signal(4,4,{0x42,0,0,0}));drainAcl();
    acl(1,signal(5,5,{0x42,0,0,0,0,0}));drainAcl();
  }
  void configureControl() {
    acl(1,signal(4,6,{0x41,0,0,0}));drainAcl();
    acl(1,signal(5,7,{0x41,0,0,0,0,0}));drainAcl();
  }
  uint8_t beginProbe(bool automatic=false){
    if(!automatic)assert(!strcmp(radio.probe(now),"accepted"));
    else assert(radio.probeBackground());
    assert(radio.probeActive()&&!radio.probeAcl()&&!radio.probeHostSignal());
    assert(takeCmd(0x0405)==createConnection(console));status(0x0405);connected(console);
    Bytes echo;assert(radio.next(echo)&&echo.size()==13&&echo[0]==2&&le16(echo.data()+7)==1&&echo[9]==8&&echo[10]!=0&&le16(echo.data()+11)==0);
    ev(0x13,{1,0x44,0,1,0});
    assert(radio.probeAcl()&&!radio.probeHostSignal()&&radio.busy());
    return echo[10];
  }
  void closeNormally() {
    assert(takeCmd(0x0406)==disconnect(handle,false));status(0x0406);disconnected();
    takeCmd(0x0c1a);complete(0x0c1a);assert(!radio.connected()&&!radio.busy());
  }
  void assertNoAAndDrain() {
    Bytes b;
    while(radio.next(b)) {
      assert(b[0]==2);
      if(le16(b.data()+7)==0x62&&b.size()>=13&&b[9]==0xa1)
        assert((b[12]&8)==0);
      ev(0x13,{1,0x44,0,1,0});
    }
  }
  void openChannel(uint16_t local,uint16_t remote,uint16_t psm){
    Bytes p;le(p,psm);le(p,remote);acl(1,signal(2,1,p));
    Bytes frame;assert(radio.next(frame)&&frame[0]==2&&frame[9]==3);
    assert(le16(frame.data()+13)==local&&le16(frame.data()+15)==remote);
    assert(radio.next(frame)&&frame[0]==2&&frame[9]==4&&le16(frame.data()+13)==remote);
    Bytes cfg;le(cfg,local);le(cfg,0);acl(1,signal(4,2,cfg));
    assert(radio.next(frame)&&frame[9]==5&&le16(frame.data()+13)==remote);
    Bytes rsp;le(rsp,local);le(rsp,0);le(rsp,0);acl(1,signal(5,3,rsp));
    Bytes credit{1};le(credit,handle);le(credit,3);ev(0x13,credit);drainAcl();
  }
};
int main(){
  const Address addr{0x66,0x55,0x44,0x33,0x22,0x11};
  auto c=createConnection(addr);assert(c.size()==17&&c[0]==1&&le16(c.data()+1)==0x0405);
  auto p=pinReply(addr);assert(p.size()==27&&p[10]==6&&std::equal(addr.begin(),addr.end(),p.begin()+11));
  assert(disconnect(0x44,true)==Bytes({1,6,4,3,0x44,0,0x15}));
  assert(disconnect(0x44,false).back()==0x13);
  // Query HID service and all attributes, consuming continuation tokens.
  Bytes query{2,0,1,0,8,0x35,3,0x19,0x11,0x24,0,1,0};
  auto ans=sdp(query);assert(ans[0]==3&&be16(ans.data()+5)==1&&be32(ans.data()+9)==0x10000);
  Bytes params{0,1,0,0,0,64,0x35,5,0x0a,0,0,0xff,0xff,0};
  Bytes full;
  for(unsigned i=0;i<20;++i){
    auto q=sdpReply(4,2,params);auto a=sdp(q);
    assert(a[0]==5);size_t n=be16(a.data()+5);assert(n<=64&&a.size()>=8+n);
    full.insert(full.end(),a.begin()+7,a.begin()+7+n);
    if(a[7+n]==0)break;
    assert(a[7+n]==2);params.resize(13);params.insert(params.end(),a.begin()+7+n,a.end());
  }
  assert(full.size()>250&&full[0]==0x36&&be16(full.data()+1)==full.size()-3);
  assert(sdp({4,0,1,0,0})[0]==1);
  Reports reports;auto status=reports.output({0xa2,0x15,0});assert(status.size()==1&&status[0][1]==0x20);
  auto ack=reports.output({0xa2,0x12,2,0x31});assert(ack[0][1]==0x22&&reports.neutral().size()==7);
  Fixture f;f.init();
  assert(std::strcmp(f.radio.power(0),"Pair your Wii first")==0);
  assert(std::strcmp(f.radio.pair(0),"accepted")==0);
  f.takeCmd(0x0c1a);f.complete(0x0c1a);
  f.incoming(addr,0x2504);f.takeCmd(0x040a);f.status(0x040a);
  f.incoming(addr);f.takeCmd(0x0409);f.status(0x0409);
  f.takeCmd(0x0c1a);f.complete(0x0c1a);f.connected(addr);
  f.openChannel(0x40,0x60,1);
  f.acl(0x40,query);f.drainAcl();
  f.openChannel(0x41,0x61,0x11);
  f.ev(0x16,Bytes(addr.begin(),addr.end()));assert(f.takeCmd(0x040d)==pinReply(addr));f.complete(0x040d);
  Bytes key(addr.begin(),addr.end());for(unsigned i=1;i<=16;++i)key.push_back(uint8_t(i));key.push_back(0);
  f.ev(0x18,key);assert(!f.radio.paired()&&f.writes==0);
  f.openChannel(0x42,0x62,0x13);
  f.acl(0x42,{0xa2,0x15,0});f.drainAcl();assert(f.radio.paired()&&f.writes==1&&f.saved.valid());
  f.now=1800;f.radio.tick(f.now);assert(f.takeCmd(0x0406).back()==0x13);f.status(0x0406);f.disconnected();
  f.takeCmd(0x0c1a);f.complete(0x0c1a);assert(!f.radio.busy()&&f.radio.paired());
  Fixture g;g.init(f.saved);assert(g.radio.paired());
  assert(std::strcmp(g.radio.power(0),"accepted")==0);
  assert(std::strcmp(g.radio.power(0),"accepted")!=0);
  assert(g.takeCmd(0x0405)==createConnection(addr));g.status(0x0405);
  g.ev(0x17,Bytes(addr.begin(),addr.end()));assert(g.takeCmd(0x040b)==keyReply(f.saved));g.complete(0x040b);
  g.connected(addr);assert(g.takeCmd(0x0406)==disconnect(Fixture::handle,true));g.status(0x0406);g.disconnected();
  g.takeCmd(0x0c1a);g.complete(0x0c1a);assert(!g.radio.busy());assert(std::strstr(g.radio.status(),"unknown"));
  Bytes frame;g.radio.tick(100000);assert(!g.radio.next(frame)); // no repeated power
  assert(g.radio.forget()&&!g.radio.paired()&&g.writes==1);
  Fixture a; a.init(f.saved); assert(std::strcmp(a.radio.pressA(0),"accepted")==0);
  a.takeCmd(0x0405);a.status(0x0405);a.connected(addr);a.takeCmd(0x0411);a.status(0x0411);
  a.ev(6,{0,0x44,0});a.drainAcl();
  a.acl(1,signal(3,1,{0x61,0,0x41,0,0,0,0,0}));a.drainAcl();
  a.acl(1,signal(3,3,{0x62,0,0x42,0,0,0,0,0}));a.drainAcl();
  a.acl(1,signal(4,4,{0x42,0,0,0}));a.drainAcl();
  a.acl(1,signal(5,5,{0x42,0,0,0,0,0}));a.drainAcl();
  a.acl(0x42,{0xa2,0x15,0});a.drainAcl();
  a.radio.tick(1);Bytes button;assert(a.radio.next(button)&&button[9]==0xa1&&button[12]==8);a.ev(0x13,{1,0x44,0,1,0});
  a.radio.tick(151);assert(a.radio.next(button)&&button[12]==0);a.ev(0x13,{1,0x44,0,1,0});
  a.radio.tick(301);assert(a.takeCmd(0x0406).back()==0x13);a.status(0x0406);a.disconnected();a.takeCmd(0x0c1a);a.complete(0x0c1a);assert(!a.radio.connected()&&!a.radio.busy());
  Fixture wake;wake.init(f.saved);wake.radio.power(0,true,5000);wake.takeCmd(0x0405);wake.status(0x0405);wake.connected(addr);wake.takeCmd(0x0406);wake.status(0x0406);wake.disconnected();assert(!wake.radio.connected()&&wake.radio.busy());wake.radio.tick(4999);assert(!wake.radio.next(button));wake.now=5000;wake.radio.tick(wake.now);wake.startHid(f.saved);wake.configureHid();
  wake.acl(0x42,{0xa2,0x15,0});wake.drainAcl();
  wake.radio.tick(5001);assert(wake.radio.next(button)&&button[12]==8);wake.ev(0x13,{1,0x44,0,1,0});
  wake.radio.tick(5151);assert(wake.radio.next(button)&&button[12]==0);wake.ev(0x13,{1,0x44,0,1,0});
  wake.radio.tick(5301);wake.closeNormally();
  // Shutdown requires authentication, both configured HID channels, real host HID output,
  // and a one-second dwell. No A report is sent; no bond is changed.
  Fixture off;off.init(f.saved);assert(!strcmp(off.radio.powerOff(0),"accepted"));
  assert(strcmp(off.radio.powerOff(0),"accepted")&&strcmp(off.radio.pressA(0),"accepted"));
  off.startHid(f.saved);off.configureHid(false);
  off.acl(0x42,{0xa2,0x15,0});off.assertNoAAndDrain();
  off.radio.tick(1000);assert(!off.radio.next(frame));
  off.configureControl();off.radio.tick(1001);assert(!off.radio.next(frame));
  off.radio.tick(2000);assert(!off.radio.next(frame));
  // Reply to a host request before shutting down; do not discard an outstanding report.
  off.acl(0x42,{0xa2,0x15,0});assert(off.radio.next(frame)&&frame[0]==2&&frame[9]==0xa1&&(frame[12]&8)==0);
  off.radio.tick(2001);assert(!off.radio.next(frame));
  off.ev(0x13,{1,0x44,0,1,0});off.radio.tick(2002);
  assert(off.takeCmd(0x0406)==disconnect(Fixture::handle,true));off.status(0x0406);off.disconnected();
  off.takeCmd(0x0c1a);off.complete(0x0c1a);assert(!off.radio.connected()&&!off.radio.busy()&&off.radio.paired()&&off.writes==0);
  assert(strstr(off.radio.status(),"Power Off sent")&&strstr(off.radio.status(),"unknown"));
  off.radio.tick(20000);assert(!off.radio.next(frame));
  // The working wake path is unchanged after shutdown.
  assert(!strcmp(off.radio.power(21000),"accepted"));off.takeCmd(0x0405);off.status(0x0405);
  off.connected(addr);assert(off.takeCmd(0x0406)==disconnect(Fixture::handle,true));off.status(0x0406);off.disconnected();
  off.takeCmd(0x0c1a);off.complete(0x0c1a);assert(!off.radio.busy()&&!off.radio.connected());
  Fixture noBond;noBond.init();assert(!strcmp(noBond.radio.powerOff(0),"Pair your Wii first"));assert(!noBond.radio.next(frame));
  Fixture noHid;noHid.init(f.saved);noHid.radio.powerOff(0);noHid.startHid(f.saved);noHid.configureHid();
  noHid.radio.tick(12000);noHid.closeNormally();assert(strstr(noHid.radio.status(),"timed out"));
  Fixture authFail;authFail.init(f.saved);authFail.radio.powerOff(0);authFail.takeCmd(0x0405);authFail.status(0x0405);
  authFail.connected(addr);authFail.takeCmd(0x0411);authFail.status(0x0411);authFail.ev(6,{5,0x44,0});
  authFail.closeNormally();assert(strstr(authFail.radio.status(),"authentication failed"));
  Fixture rejectedOff;rejectedOff.init(f.saved);rejectedOff.radio.powerOff(0);rejectedOff.startHid(f.saved);rejectedOff.configureHid();
  rejectedOff.acl(0x42,{0xa2,0x15,0});rejectedOff.assertNoAAndDrain();
  rejectedOff.radio.tick(1);rejectedOff.radio.tick(1001);assert(rejectedOff.takeCmd(0x0406).back()==0x15);
  rejectedOff.status(0x0406,0x12);rejectedOff.closeNormally();assert(strstr(rejectedOff.radio.status(),"rejected"));
  Fixture remoteLost;remoteLost.init(f.saved);remoteLost.radio.powerOff(0);remoteLost.startHid(f.saved);
  remoteLost.disconnected(0x13);remoteLost.takeCmd(0x0c1a);remoteLost.complete(0x0c1a);
  assert(!remoteLost.radio.connected()&&!remoteLost.radio.busy()&&strstr(remoteLost.radio.status(),"before completion"));
  Fixture unreachable;unreachable.init(f.saved);unreachable.radio.powerOff(0);
  unreachable.takeCmd(0x0405);unreachable.status(0x0405,4);unreachable.takeCmd(0x0c1a);unreachable.complete(0x0c1a);
  assert(!unreachable.radio.connected()&&!unreachable.radio.busy()&&strstr(unreachable.radio.status(),"Power Off connection rejected"));

  // Probe is an explicitly requested ACL-only diagnostic. It never authenticates
  // proactively, opens HID/SDP channels or sends a power disconnect.
  Fixture probe;probe.init(f.saved);assert(!strcmp(probe.radio.probeResult(),"not_run"));
  uint8_t echoId=probe.beginProbe();
  assert(strcmp(probe.radio.probe(0),"accepted")&&strcmp(probe.radio.power(0),"accepted")&&strcmp(probe.radio.powerOff(0),"accepted"));
  assert(!probe.radio.next(frame)); // no authentication request or channel open
  // Ignore unsolicited replies with the wrong identifier and payloads outside signaling.
  probe.acl(1,signal(9,uint8_t(echoId+1),{}));assert(probe.radio.probeActive()&&!probe.radio.next(frame));
  probe.acl(0x42,{0xa2,0x15,0});assert(!probe.radio.next(frame));
  // A host trying to establish HID receives a refusal, never an accepted slot.
  probe.acl(1,signal(2,8,{0x11,0,0x60,0}));
  assert(probe.radio.next(frame)&&frame[0]==2&&le16(frame.data()+7)==1&&frame[9]==3&&le16(frame.data()+13)==0&&le16(frame.data()+15)==0x60&&le16(frame.data()+17)==2);
  probe.ev(0x13,{1,0x44,0,1,0});
  assert(!probe.radio.next(frame)&&probe.radio.probeHostSignal());
  probe.acl(1,signal(9,echoId,{}));probe.closeNormally();
  assert(!probe.radio.probeActive()&&!strcmp(probe.radio.probeResult(),"echo_reply")&&probe.radio.probeAcl()&&probe.radio.probeHostSignal()&&probe.radio.probeHciStatus()==0&&probe.radio.probeDisconnectReason()==0x16);
  assert(probe.radio.paired()&&probe.writes==0);
  probe.radio.tick(100000);assert(!probe.radio.next(frame)); // no scheduled probes
  // Wake still works after probing, and the previous probe result remains available.
  assert(!strcmp(probe.radio.power(100000),"accepted"));probe.takeCmd(0x0405);probe.status(0x0405);probe.connected(addr);
  assert(probe.takeCmd(0x0406)==disconnect(Fixture::handle,true));probe.status(0x0406);probe.disconnected();probe.takeCmd(0x0c1a);probe.complete(0x0c1a);
  assert(!strcmp(probe.radio.probeResult(),"echo_reply"));
  Fixture silent;silent.init(f.saved);silent.beginProbe();silent.radio.tick(2999);assert(!silent.radio.next(frame));
  silent.radio.tick(3000);silent.closeNormally();assert(!strcmp(silent.radio.probeResult(),"echo_timeout")&&silent.radio.probeAcl()&&!silent.radio.probeHostSignal());
  Fixture refuse;refuse.init(f.saved);echoId=refuse.beginProbe();refuse.acl(1,signal(1,echoId,{0,0}));
  refuse.closeNormally();assert(!strcmp(refuse.radio.probeResult(),"echo_rejected")&&refuse.radio.probeHostSignal());
  Fixture pageFail;pageFail.init(f.saved);pageFail.radio.probe(0);pageFail.takeCmd(0x0405);pageFail.status(0x0405);pageFail.connected(addr,4);
  pageFail.takeCmd(0x0c1a);pageFail.complete(0x0c1a);assert(!pageFail.radio.busy()&&!pageFail.radio.probeAcl()&&!strcmp(pageFail.radio.probeResult(),"connect_failed")&&pageFail.radio.probeHciStatus()==4);
  Fixture probeTimeout;probeTimeout.init(f.saved);probeTimeout.radio.probe(0);probeTimeout.takeCmd(0x0405);probeTimeout.status(0x0405);
  probeTimeout.radio.tick(10000);probeTimeout.takeCmd(0x0408);probeTimeout.complete(0x0408);
  probeTimeout.takeCmd(0x0c1a);probeTimeout.complete(0x0c1a);assert(!probeTimeout.radio.busy()&&!strcmp(probeTimeout.radio.probeResult(),"connect_timeout"));
  Fixture late;late.init(f.saved);late.radio.probe(0);late.takeCmd(0x0405);late.status(0x0405);late.radio.tick(10000);late.takeCmd(0x0408);
  late.connected(addr);late.complete(0x0408,0x0c);late.closeNormally();assert(!strcmp(late.radio.probeResult(),"connect_timeout"));
  Fixture probeLost;probeLost.init(f.saved);probeLost.beginProbe();probeLost.disconnected(0x13);
  probeLost.takeCmd(0x0c1a);probeLost.complete(0x0c1a);assert(!probeLost.radio.probeActive()&&!strcmp(probeLost.radio.probeResult(),"remote_disconnected")&&probeLost.radio.probeDisconnectReason()==0x13);
  Fixture noProbeBond;noProbeBond.init();assert(!strcmp(noProbeBond.radio.probe(0),"Pair your Wii first")&&!noProbeBond.radio.next(frame));
  assert(probe.radio.forget()&&!strcmp(probe.radio.probeResult(),"not_run"));
  // Power-state classification and scheduler. No optimistic state changes.
  Fixture monitor;monitor.init(f.saved);assert(!strcmp(monitor.radio.consolePower(),"unknown"));
  monitor.radio.monitorPower(0);monitor.radio.monitorPower(1999);assert(!monitor.radio.next(frame));
  monitor.now=2000;monitor.radio.monitorPower(monitor.now);assert(monitor.radio.probeBackground()&&!monitor.radio.actionBusy());
  echoId=monitor.beginProbe(true);monitor.acl(1,signal(9,echoId,{}));monitor.closeNormally();
  assert(!strcmp(monitor.radio.consolePower(),"on")&&!monitor.radio.probeBackground());
  // Stable on is kept between checks, and a check is started only every 30 s.
  monitor.radio.monitorPower(31999);assert(!monitor.radio.next(frame));
  monitor.now=32000;monitor.radio.monitorPower(monitor.now);monitor.beginProbe(true);
  assert(!strcmp(monitor.radio.consolePower(),"on"));
  monitor.now=35000;monitor.radio.tick(monitor.now);monitor.closeNormally();
  assert(!strcmp(monitor.radio.consolePower(),"unknown")); // first silent success is tentative
  monitor.radio.monitorPower(35999);assert(!monitor.radio.next(frame));
  monitor.now=36000;monitor.radio.monitorPower(monitor.now);monitor.beginProbe(true);
  monitor.now=39000;monitor.radio.tick(monitor.now);monitor.closeNormally();
  assert(!strcmp(monitor.radio.consolePower(),"off"));
  monitor.radio.monitorPower(68999);assert(!monitor.radio.next(frame));
  monitor.now=69000;monitor.radio.monitorPower(monitor.now);monitor.beginProbe(true);
  monitor.now=72000;monitor.radio.tick(monitor.now);monitor.closeNormally();
  assert(!strcmp(monitor.radio.consolePower(),"off")); // repeated stable standby
  // A positive echo supersedes prior standby immediately.
  monitor.now=102000;monitor.radio.monitorPower(monitor.now);echoId=monitor.beginProbe(true);
  monitor.acl(1,signal(9,echoId,{}));monitor.closeNormally();assert(!strcmp(monitor.radio.consolePower(),"on"));
  // A page failure is unknown, not off. A later off needs two fresh samples.
  monitor.now=132000;monitor.radio.monitorPower(monitor.now);monitor.takeCmd(0x0405);monitor.status(0x0405);monitor.connected(addr,4);
  monitor.takeCmd(0x0c1a);monitor.complete(0x0c1a);assert(!strcmp(monitor.radio.consolePower(),"unknown"));
  monitor.now=162000;monitor.radio.monitorPower(monitor.now);monitor.beginProbe(true);monitor.now=165000;monitor.radio.tick(monitor.now);monitor.closeNormally();
  assert(!strcmp(monitor.radio.consolePower(),"unknown"));
  // A host signal without an echo is ambiguous and clears the standby streak.
  monitor.now=166000;monitor.radio.monitorPower(monitor.now);echoId=monitor.beginProbe(true);
  monitor.acl(1,signal(9,uint8_t(echoId+1),{}));monitor.now=169000;monitor.radio.tick(monitor.now);monitor.closeNormally();
  assert(!strcmp(monitor.radio.consolePower(),"unknown")&&monitor.radio.probeHostSignal());
  monitor.now=199000;monitor.radio.monitorPower(monitor.now);monitor.beginProbe(true);monitor.now=202000;monitor.radio.tick(monitor.now);monitor.closeNormally();
  assert(!strcmp(monitor.radio.consolePower(),"unknown"));
  // Local ACL starvation cannot be classified as standby.
  Fixture undelivered;undelivered.init(f.saved);undelivered.radio.probe(0);undelivered.takeCmd(0x0405);undelivered.status(0x0405);undelivered.connected(addr);
  assert(undelivered.radio.next(frame)&&frame[9]==8); // deliberately do not return ACL credit
  undelivered.now=3000;undelivered.radio.tick(undelivered.now);undelivered.closeNormally();
  assert(!strcmp(undelivered.radio.probeResult(),"echo_not_delivered")&&!strcmp(undelivered.radio.consolePower(),"unknown"));
  // Queue one explicit command while a background probe occupies the ACL link,
  // then run it once, after probe teardown. Do not infer the result of a command.
  Fixture queued;queued.init(f.saved);queued.radio.monitorPower(0);queued.now=2000;queued.radio.monitorPower(queued.now);
  echoId=queued.beginProbe(true);assert(!strcmp(queued.radio.power(queued.now,true,5000),"accepted")&&queued.radio.actionPending()&&queued.radio.actionBusy());
  assert(strcmp(queued.radio.powerOff(queued.now),"accepted"));
  queued.acl(1,signal(9,echoId,{}));assert(queued.takeCmd(0x0406)==disconnect(Fixture::handle,false));queued.status(0x0406);queued.disconnected();
  queued.takeCmd(0x0c1a);queued.complete(0x0c1a);
  assert(queued.radio.actionPending()&&queued.radio.busy()&&!queued.radio.connected()&&!strcmp(queued.radio.consolePower(),"unknown"));
  queued.radio.monitorPower(queued.now);assert(!queued.radio.actionPending()&&queued.radio.busy());
  queued.takeCmd(0x0405);queued.status(0x0405);queued.connected(addr);assert(queued.takeCmd(0x0406)==disconnect(Fixture::handle,true));queued.status(0x0406);queued.disconnected();
  queued.now=7000;queued.radio.tick(queued.now);queued.startHid(f.saved);queued.configureHid();queued.acl(0x42,{0xa2,0x15,0});queued.drainAcl();
  queued.now=7001;queued.radio.tick(queued.now);assert(queued.radio.next(button)&&button[12]==8);queued.ev(0x13,{1,0x44,0,1,0});
  queued.now=7151;queued.radio.tick(queued.now);assert(queued.radio.next(button)&&button[12]==0);queued.ev(0x13,{1,0x44,0,1,0});
  queued.now=7301;queued.radio.tick(queued.now);queued.closeNormally();
  assert(!strcmp(queued.radio.consolePower(),"unknown"));
  queued.radio.monitorPower(7301);queued.radio.monitorPower(9300);assert(!queued.radio.next(frame));
  queued.now=9301;queued.radio.monitorPower(queued.now);echoId=queued.beginProbe(true);queued.acl(1,signal(9,echoId,{}));queued.closeNormally();
  assert(!strcmp(queued.radio.consolePower(),"on"));
  // An explicit Power Off clears the confirmed power state before it sends.
  assert(!strcmp(queued.radio.powerOff(9400),"accepted")&&!strcmp(queued.radio.consolePower(),"unknown"));
  // Scheduler survives millis rollover, and an unpaired device never probes.
  Fixture roll;roll.init(f.saved);roll.radio.monitorPower(0xffffff00u);roll.radio.monitorPower(0xffffff00u+1999u);assert(!roll.radio.next(frame));
  roll.now=0xffffff00u+2000u;roll.radio.monitorPower(roll.now);assert(roll.radio.probeBackground());roll.beginProbe(true);
  Fixture none;none.init();none.radio.monitorPower(0);none.radio.monitorPower(100000);assert(!none.radio.next(frame));
  Fixture timeout;timeout.init(f.saved);assert(std::strcmp(timeout.radio.power(0),"accepted")==0);
  timeout.takeCmd(0x0405);timeout.status(0x0405);timeout.radio.tick(10000);timeout.takeCmd(0x0408);timeout.complete(0x0408);
  timeout.takeCmd(0x0c1a);timeout.complete(0x0c1a);assert(!timeout.radio.busy());assert(!timeout.radio.next(frame));
  Fixture rejected;rejected.init(f.saved);rejected.radio.power(0);rejected.takeCmd(0x0405);rejected.status(0x0405,4);
  rejected.takeCmd(0x0c1a);rejected.complete(0x0c1a);assert(!rejected.radio.busy()&&!rejected.radio.next(frame));
  Fixture expired;expired.init();expired.radio.pair(0);expired.takeCmd(0x0c1a);expired.complete(0x0c1a);
  expired.radio.tick(45000);expired.takeCmd(0x0c1a);expired.complete(0x0c1a);assert(!expired.radio.paired());
  std::puts("PASS: HCI initialization, SDP continuation, legacy PIN, HID pairing, persisted bond, normal disconnect, one-shot wake, Wake + A, authenticated Power Off, no A during shutdown, normal cleanup, ACL-only L2CAP probe, state classification, polling cadence, queued commands, timeouts and rejection");
}
