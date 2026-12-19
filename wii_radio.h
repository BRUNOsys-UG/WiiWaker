// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "wii_protocol.h"
#include <deque>
#include <functional>

namespace wii {
// Single-owner protocol engine. The device adapter feeds packets and sends
// queued frames from its main loop; no controller callbacks mutate state.
class Radio {
public:
  enum class State { Initializing, Idle, Pairing, PairLink, PowerConnect, PowerDisconnect, WakeDelay, HidConnect, HidLink, ProbeConnect, ProbeLink, ProbeCancel, ProbeClosing, Closing, Failed };
  using Save = std::function<bool(const Bond&)>;
  explicit Radio(Save save):save_(std::move(save)) {}
  void begin(const Bond &bond,uint32_t now) {
    bond_=bond; state_=State::Initializing; since_=now; result_="Initializing Bluetooth";
    queue(0x0c03,{});
    queue(0x0c01,{0xff,0xff,0xfb,0xff,0x07,0xf8,0xbf,0x3d});
    Bytes name(248,0);const char *n="Nintendo RVL-CNT-01";std::memcpy(name.data(),n,std::strlen(n));queue(0x0c13,name);
    queue(0x0c24,{0x04,0x25,0x00}); // Wii Remote class
    queue(0x0c18,{0x00,0x20}); // page timeout 5.12 s
    queue(0x0c1a,{0}); // no scan when parked
    queue(0x0c3a,{1,0x00,0x8b,0x9e}); // limited inquiry access code
    queue(0x0c20,{0}); // do not demand local authentication
    queue(0x1005,{}); // controller ACL buffer capacity
  }
  bool ready() const { return state_!=State::Initializing&&state_!=State::Failed; }
  bool busy() const { return (state_!=State::Idle&&state_!=State::Failed)||pending_!=Action::None; }
  // A background ACL probe is not a controller session. Accept one explicit
  // command while it runs, then dispatch only after normal disconnect.
  bool actionBusy() const {return busy()&&!(probeActive()&&probeBackground_&&pending_==Action::None);}
  bool actionPending() const {return pending_!=Action::None;}
  const char *consolePower() const {
    return consolePower_==ConsolePower::On?"on":consolePower_==ConsolePower::Off?"off":"unknown";
  }
  bool probeBackground() const {return probeActive()&&probeBackground_;}
  bool connected() const { return handle_!=0xffff; }
  bool paired() const { return bond_.valid(); }
  State state() const { return state_; }
  const Bond &bond() const { return bond_; }
  const char *status() const {return result_;}
  bool probeActive() const {
    return state_==State::ProbeConnect||state_==State::ProbeLink||state_==State::ProbeCancel||state_==State::ProbeClosing;
  }
  const char *probeResult() const {return probeResult_;}
  bool probeAcl() const {return probeAcl_;}
  bool probeHostSignal() const {return probeHostSignal_;}
  uint8_t probeHciStatus() const {return probeHciStatus_;}
  uint8_t probeDisconnectReason() const {return probeDisconnectReason_;}
  const char *probe(uint32_t now) {
    if(!ready()||busy()||connected())return "Bluetooth busy or unavailable";
    if(!paired())return "Pair your Wii first";
    startProbe(now,false);return "accepted";
  }
  // Called in the foreground loop after HTTP/MQTT dispatch and the radio tick.
  // Never run in parallel with a controller operation, pairing, or reset.
  void monitorPower(uint32_t now) {
    if(!ready()||!paired()) {monitorScheduled_=false;return;}
    if(state_!=State::Idle||connected())return;
    if(!commands_.empty()||inflight_!=0||!commandCredit_)return;
    if(pending_!=Action::None) {
      const auto action=pending_;const auto delay=pendingDelay_;
      pending_=Action::None;startAction(action,now,delay);return;
    }
    if(!monitorScheduled_) {scheduleProbe(now,2000);return;}
    if(uint32_t(now-probeScheduledAt_)>=probeInterval_)startProbe(now,true);
  }
  const char *pair(uint32_t now) {
    if(!ready()||busy()) return "Bluetooth busy or unavailable";
    if(paired()) return "Remove the saved pairing before starting a new one";
    state_=State::Pairing; since_=now; result_="Pairing window open";
    queue(0x0c1a,{3});return "accepted";
  }
  const char *power(uint32_t now, bool autoA=false, uint32_t delay=5000) {
    return submitAction(autoA?Action::WakeA:Action::Wake,now,delay);
  }
  const char *pressA(uint32_t now) {return submitAction(Action::PressA,now,0);}
  const char *powerOff(uint32_t now) {return submitAction(Action::PowerOff,now,0);}
  // Clear a bonded identity only while idle. No new peer is accepted silently.
  bool forget() { if(busy()||connected()) return false; Bond b{}; if(!save_(b)) return false; bond_=b; resetProbe();invalidatePower();result_="Pairing removed";return true; }
  void tick(uint32_t now) {
    if(state_==State::Initializing && now-since_>=10000) fail("Bluetooth initialization timed out");
    if(state_==State::Pairing && now-since_>=45000) finish("Pairing timed out");
    if(state_==State::PairLink) {
      if(pairStored_&&now-readyAt_>=1800) close(now,"Pairing saved",false);
      else if(now-since_>=20000) close(now,"Pairing handshake timed out",false);
      else if(interruptReady()&&now-lastReport_>=100) {
        lastReport_=now; sendL2(interrupt_.remote,reports_.neutral());
      }
    }
    if(state_==State::ProbeConnect&&now-since_>=10000) {
      state_=State::ProbeCancel;since_=now;probeResult_="connect_timeout";result_="Power probe: cancelling connection";
      queue(0x0408,Bytes(bond_.address.begin(),bond_.address.end()));
    }
    if(state_==State::ProbeLink&&now-since_>=3000) {
      // A stalled local transport must never look like a silent standby host.
      const bool delivered=probeEchoSent_&&acl_.empty()&&aclCredit_==aclCapacity_;
      probeClose(now,delivered?"echo_timeout":"echo_not_delivered",
        delivered?"Power probe: no echo reply":"Power probe: echo delivery unconfirmed");
    }
    if((state_==State::ProbeCancel||state_==State::ProbeClosing)&&now-since_>=6000)
      fail("Power probe cleanup timed out; restart before retrying");
    if(state_==State::WakeDelay && now-since_>=delay_) startHid(now);
    if(state_==State::HidLink) {
      if(now-since_>=12000) close(now,powerOff_?"Power Off HID handshake timed out":"A handshake or delivery timed out",false);
      else if(powerOff_) {
        // Unlike wake, shutdown needs a fully initialized, authenticated HID session.
        // Never send A on this path and never send a power disconnect on a failed handshake.
        const bool hidReady=hidAuthenticated_&&channelReady(control_)&&interruptReady()&&gotHidOutput_;
        const bool delivered=acl_.empty()&&aclCredit_==aclCapacity_;
        if(!hidReady) offReady_=false;
        else if(!offReady_&&delivered) {
          offReady_=true;offReadyAt_=now;result_="Power Off: HID ready";
        } else if(offReady_&&now-offReadyAt_>=1000&&delivered) {
          close(now,"Power Off command submitted",true);
        }
      }
      else if(interruptReady()&&gotHidOutput_) {
        if(buttonStage_==0) {auto b=reports_.neutral();b[3]|=8;sendL2(interrupt_.remote,b);buttonStage_=1;buttonAt_=now;}
        else if(buttonStage_==1&&now-buttonAt_>=150&&acl_.empty()&&aclCredit_==aclCapacity_) {sendL2(interrupt_.remote,reports_.neutral());buttonStage_=2;buttonAt_=now;}
        else if(buttonStage_==2&&now-buttonAt_>=150&&acl_.empty()&&aclCredit_==aclCapacity_) close(now,"A sent; console state unknown",false);
      }
    }
    if((state_==State::PowerConnect||state_==State::HidConnect) && now-since_>=10000) {
      queue(0x0408,Bytes(bond_.address.begin(),bond_.address.end()));
      state_=State::Closing; since_=now; result_=powerOff_?"Power Off connection timed out":"Power connection timed out";
    }
    if((state_==State::PowerDisconnect||state_==State::Closing)&&now-since_>=6000) fail("Bluetooth operation timed out; restart before retrying");
  }
  // Only pop a frame once the VHCI controller confirms it can accept a packet.
  bool next(Bytes &frame) {
    if(!commands_.empty()&&commandCredit_&&inflight_==0) {
      frame=std::move(commands_.front());commands_.pop_front();inflight_=le16(frame.data()+1);--commandCredit_;return true;
    }
    if(!acl_.empty()&&aclCredit_&&connected()) {
      frame=std::move(acl_.front());acl_.pop_front();--aclCredit_;
      if(state_==State::ProbeLink&&frame.size()==13&&le16(frame.data()+7)==1&&frame[9]==8&&frame[10]==probeEchoId_)
        probeEchoSent_=true;
      return true;
    }
    return false;
  }
  void input(const uint8_t *p,size_t n,uint32_t now) {
    if(n==0||state_==State::Failed) return;
    if(p[0]==4) {
      if(n<3||size_t(p[2])+3!=n)return;
      event(p[1],p+3,n-3,now);
    } else if(p[0]==2) receiveAcl(p,n,now);
  }
  void transportFailed() { fail("Bluetooth transport overflow; restart required"); }
private:
  struct Channel { uint16_t local,remote; bool configured,peerConfigured; };
  static constexpr uint16_t Invalid=0xffff;
  Save save_; Bond bond_{},candidate_{}; Address peer_{};
  State state_=State::Initializing;
  const char *result_="Not initialized";
  uint32_t since_=0,readyAt_=0,lastReport_=0;
  enum class ConsolePower { Unknown, On, Off };
  enum class Action { None, Wake, WakeA, PressA, PowerOff };
  ConsolePower consolePower_=ConsolePower::Unknown;
  Action pending_=Action::None;
  uint32_t pendingDelay_=0,probeScheduledAt_=0,probeInterval_=30000;
  bool monitorScheduled_=false,probeBackground_=false;
  uint8_t offSamples_=0;
  void invalidatePower() {
    consolePower_=ConsolePower::Unknown;offSamples_=0;monitorScheduled_=false;
  }
  void scheduleProbe(uint32_t now,uint32_t interval) {
    probeScheduledAt_=now;probeInterval_=interval;monitorScheduled_=true;
  }
  void startProbe(uint32_t now,bool background) {
    resetProbe();probeBackground_=background;
    state_=State::ProbeConnect;since_=now;probeResult_="connecting";result_="Power probe: connecting";
    commands_.push_back(createConnection(bond_.address));
  }
  void startAction(Action action,uint32_t now,uint32_t delay) {
    invalidatePower();
    if(action==Action::Wake||action==Action::WakeA) {
      autoA_=action==Action::WakeA;delay_=delay;powerOff_=false;
      state_=State::PowerConnect;since_=now;result_="Connecting for Power";
      commands_.push_back(createConnection(bond_.address));
    } else {
      autoA_=false;startHid(now,action==Action::PowerOff);
    }
  }
  const char *submitAction(Action action,uint32_t now,uint32_t delay) {
    if(!ready()||actionBusy())return "Bluetooth busy or unavailable";
    if(!paired())return "Pair your Wii first";
    if(probeActive()&&probeBackground_) {
      pending_=action;pendingDelay_=delay;invalidatePower();
    } else startAction(action,now,delay);
    return "accepted";
  }
  // Classify power state after clean ACL teardown.
  // Silence alone is not evidence that the Wii is off: require two consecutive
  // ACL successes with no host signaling and normal disconnect.
  void classifyProbe(uint32_t now) {
    if(pending_!=Action::None){invalidatePower();return;}
    const bool clean=probeAcl_&&probeHciStatus_==0&&probeDisconnectReason_==0x16;
    if(clean&&probeHostSignal_&&std::strcmp(probeResult_,"echo_reply")==0) {
      consolePower_=ConsolePower::On;offSamples_=0;scheduleProbe(now,30000);
    } else if(clean&&!probeHostSignal_&&std::strcmp(probeResult_,"echo_timeout")==0) {
      if(offSamples_<2)++offSamples_;
      consolePower_=offSamples_>=2?ConsolePower::Off:ConsolePower::Unknown;
      scheduleProbe(now,offSamples_>=2?30000:1000);
    } else {
      invalidatePower();scheduleProbe(now,30000);
    }
  }
  const char *probeResult_="not_run";
  bool probeAcl_=false,probeHostSignal_=false,probeEchoSent_=false;
  uint8_t probeHciStatus_=0,probeDisconnectReason_=0,probeEchoId_=0;
  void resetProbe(){
    probeResult_="not_run";probeAcl_=probeHostSignal_=probeEchoSent_=false;
    probeHciStatus_=probeDisconnectReason_=probeEchoId_=0;
  }
  void finishProbe(uint32_t now,const char *outcome,const char *msg){
    probeResult_=outcome;classifyProbe(now);finish(msg);
  }
  void probeClose(uint32_t now,const char *outcome,const char *msg){
    probeResult_=outcome;result_=msg;since_=now;acl_.clear();
    if(!connected()){finishProbe(now,outcome,msg);return;}
    state_=State::ProbeClosing;
    commands_.push_back(disconnect(handle_,false)); // never use power reason 0x15
  }
  void probeSignals(const Bytes &p,uint32_t now){
    for(size_t off=0;off+4<=p.size();) {
      const auto code=p[off],id=p[off+1];const auto n=le16(p.data()+off+2);off+=4;
      if(!id||off+n>p.size())return;
      const uint8_t *v=p.data()+off;off+=n;
      probeHostSignal_=true;
      if(code==9&&id==probeEchoId_){probeClose(now,"echo_reply","Power probe: echo reply received");return;}
      if(code==1&&id==probeEchoId_&&n>=2){probeClose(now,"echo_rejected","Power probe: echo rejected by host");return;}
      if(code==2&&n==4){
        // Refuse every incoming connection request, including HID and SDP.
        Bytes r;le(r,0);le(r,le16(v+2));le(r,2);le(r,0);sig(3,id,r);
      } else if(code==8)sig(9,id,Bytes(v,v+n));
      else if(code==10&&n==2){Bytes r;le(r,le16(v));le(r,1);sig(11,id,r);}
    }
  }
  bool autoA_=false,powerOff_=false,hidAuthenticated_=false,offReady_=false;
  uint32_t offReadyAt_=0;
  uint32_t delay_=5000,buttonAt_=0;
  unsigned buttonStage_=0;
  void startHid(uint32_t now,bool powerOff=false) {
    state_=State::HidConnect;since_=now;buttonStage_=0;gotHidOutput_=false;
    powerOff_=powerOff;hidAuthenticated_=offReady_=false;
    result_=powerOff_?"Connecting for Power Off":"Connecting for A";commands_.push_back(createConnection(bond_.address));
  }
  void openHid(Channel &c,uint16_t psmValue) {
    Bytes p;le(p,psmValue);le(p,c.local);sig(2,nextId(),p);
  }
  bool pairStored_=false,gotKey_=false,gotHidOutput_=false;
  uint16_t handle_=Invalid,inflight_=0,aclCapacity_=0,aclCredit_=0,aclMtu_=0;
  unsigned commandCredit_=1;
  uint8_t signalId_=0;
  std::deque<Bytes> commands_,acl_;
  Bytes receive_;
  size_t receiveExpected_=0;
  Channel sdp_{0x40,0,false,false},control_{0x41,0,false,false},interrupt_{0x42,0,false,false};
  Reports reports_;
  uint8_t nextId(){return ++signalId_?signalId_:++signalId_;}
  static Address address(const uint8_t *p){Address a{};std::copy(p,p+6,a.begin());return a;}
  void queue(uint16_t op,const Bytes &p) {
    if(commands_.size()>=32){fail("Bluetooth command queue overflow");return;}
    commands_.push_back(command(op,p));
  }
  void fail(const char *msg) {
    if(probeActive())probeResult_="probe_failed";
    pending_=Action::None;invalidatePower();
    state_=State::Failed;result_=msg;commands_.clear();acl_.clear();
  }
  void clearLink() {
    handle_=Invalid; acl_.clear();receive_.clear();receiveExpected_=0;
    aclCredit_=aclCapacity_;sdp_={0x40,0,false,false};control_={0x41,0,false,false};interrupt_={0x42,0,false,false};
    reports_.reset();
  }
  void finish(const char *msg) {
    clearLink();state_=State::Idle;result_=msg;queue(0x0c1a,{0});
  }
  void close(uint32_t now,const char *msg,bool power) {
    acl_.clear();result_=msg;since_=now;
    if(!connected()){finish(msg);return;}
    state_=power?State::PowerDisconnect:State::Closing;
    commands_.push_back(disconnect(handle_,power));
  }
  static bool channelReady(const Channel &c) {return c.remote&&c.configured&&c.peerConfigured;}
  bool interruptReady() const {return channelReady(interrupt_);}
  void maybeSave(uint32_t now) {
    if(state_!=State::PairLink||pairStored_||!gotKey_||!gotHidOutput_||!interruptReady())return;
    if(!candidate_.valid()||!save_(candidate_)){close(now,"Could not save pairing",false);return;}
    bond_=candidate_;pairStored_=true;readyAt_=now;result_="Pairing saved";
  }
  void commandResult(uint16_t op,uint8_t status,const uint8_t *params,size_t n,uint32_t now) {
    if(op==inflight_)inflight_=0;
    if(state_==State::Initializing) {
      if(status){fail("Bluetooth initialization command rejected");return;}
      if(op==0x1005) {
        if(n<8){fail("Invalid ACL buffer capacity");return;}
        aclMtu_=le16(params+1);aclCapacity_=aclCredit_=le16(params+4);
        if(aclMtu_<27||!aclCapacity_){fail("Invalid ACL buffer capacity");return;}
        state_=State::Idle;result_=paired()?"Ready for Power":"Pair your Wii";
      }
      return;
    }
    if(probeActive()) {
      if(op==0x0405&&state_==State::ProbeConnect&&status){
        probeHciStatus_=status;finishProbe(now,"connect_rejected","Power probe: connection rejected");return;
      }
      if(op==0x0408&&state_==State::ProbeCancel){
        if(status)probeHciStatus_=status; // await a racing Connection Complete or cleanup timeout
        else finishProbe(now,"connect_timeout","Power probe: connection timed out");
        return;
      }
      if(op==0x0406&&state_==State::ProbeClosing){
        if(status){probeHciStatus_=status;fail("Power probe disconnect rejected; restart required");}
        return;
      }
      if(op==0x040b&&status){
        probeHciStatus_=status;
        if(state_==State::ProbeLink)probeClose(now,"key_rejected","Power probe: saved key rejected");
        return;
      }
    }
    if(!status) {
      if(op==0x0408 && state_==State::Closing && !connected())finish(result_);
      return;
    }
    if(op==0x0405&&(state_==State::PowerConnect||state_==State::HidConnect))finish(powerOff_?"Power Off connection rejected":"Power connection rejected");
    else if(op==0x0411&&state_==State::HidLink)close(now,"HID authentication rejected",false);
    else if(op==0x0406) {
      // If the shutdown reason is rejected, still release the temporary controller.
      if(powerOff_&&state_==State::PowerDisconnect&&connected())close(now,"Power Off rejected; disconnecting normally",false);
      else fail("Bluetooth disconnect rejected; restart required");
    }
    else if(op==0x0409&&state_==State::PairLink)finish("Pairing connection rejected");
    else if(op==0x0c1a)fail("Bluetooth scan configuration rejected");
    else if(op==0x040b||op==0x040d){if(connected())close(now,"Bluetooth authentication rejected",false);else if(state_==State::PowerConnect)result_="Bluetooth authentication rejected";}
  }
  void event(uint8_t code,const uint8_t *p,size_t n,uint32_t now) {
    switch(code) {
    case 0x0e: // command complete
      if(n>=4) {commandCredit_=p[0];commandResult(le16(p+1),p[3],p+3,n-3,now);}break;
    case 0x0f: // command status
      if(n>=4){commandCredit_=p[1];commandResult(le16(p+2),p[0],nullptr,0,now);}break;
    case 0x04: // incoming ACL request: only a console during explicit sync
      if(n>=10) {
        Address a=address(p);Bytes args(a.begin(),a.end());
        const uint32_t cod=uint32_t(p[6])|uint32_t(p[7])<<8|uint32_t(p[8])<<16;
        if(state_==State::Pairing&&p[9]==1&&(cod&0x1ffc)==0x0448) {
          peer_=a;candidate_=Bond{};candidate_.address=a;gotKey_=gotHidOutput_=pairStored_=false;
          state_=State::PairLink;since_=now;result_="Synchronizing Wii Remote";
          args.push_back(1);queue(0x0409,args);queue(0x0c1a,{0});
        } else {args.push_back(0x0f);queue(0x040a,args);}
      } break;
    case 0x03: // connection complete
      if(n>=11) {
        const Address a=address(p+3);const uint16_t h=le16(p+1)&0x0fff;
        if((state_==State::ProbeConnect||state_==State::ProbeCancel)&&a==bond_.address){
          const bool cancelled=state_==State::ProbeCancel;
          if(p[0]){
            probeHciStatus_=p[0];finishProbe(now,cancelled?"connect_timeout":"connect_failed","Power probe: connection failed");break;
          }
          if(p[9]!=1){commands_.push_back(disconnect(h,false));finishProbe(now,"unexpected_link_type","Power probe: unexpected link type");break;}
          handle_=h;aclCredit_=aclCapacity_;probeAcl_=true;
          if(cancelled){probeClose(now,"connect_timeout","Power probe: late connection closed");break;}
          state_=State::ProbeLink;since_=now;probeResult_="waiting_echo";result_="Power probe: waiting for L2CAP echo";
          probeEchoId_=nextId();sig(8,probeEchoId_,{});break;
        }
        const bool intended=(state_==State::PairLink&&a==peer_)||((state_==State::PowerConnect||state_==State::HidConnect)&&a==bond_.address);
        if(p[0]) {if(intended)finish(powerOff_&&state_==State::HidConnect?"Power Off connection failed":state_==State::PowerConnect?"Power connection failed":"Pairing connection failed"); break;}
        if(!intended||p[9]!=1) {commands_.push_back(disconnect(h,false));break;}
        handle_=h;aclCredit_=aclCapacity_;
        if(state_==State::PowerConnect)close(now,"Power command submitted",true);
        else if(state_==State::HidConnect){state_=State::HidLink;since_=now;queue(0x0411,{uint8_t(h),uint8_t(h>>8)});}
      } break;
    case 0x17: // stored link key request
      if(n==6) {
        const Address a=address(p);
        if(paired()&&a==bond_.address&&(state_==State::PowerConnect||state_==State::PowerDisconnect||state_==State::HidConnect||state_==State::HidLink||state_==State::ProbeConnect||state_==State::ProbeLink))commands_.push_back(keyReply(bond_));
        else queue(0x040c,Bytes(a.begin(),a.end()));
      }break;
    case 0x16: // PIN request, legacy permanent pairing
      if(n==6) {
        const Address a=address(p);
        if(state_==State::PairLink&&a==peer_)commands_.push_back(pinReply(a));
        else queue(0x040e,Bytes(a.begin(),a.end()));
      }break;
    case 0x18: // link key notification
      if(n>=23&&state_==State::PairLink&&address(p)==peer_) {
        std::copy(p+6,p+22,candidate_.key.begin());gotKey_=true;maybeSave(now);
      }break;
    case 0x06: // authentication complete
      if(n>=3&&connected()&&le16(p+1)==handle_) {
        if(p[0]&&state_==State::ProbeLink){probeHciStatus_=p[0];probeClose(now,"authentication_failed","Power probe: authentication failed");}
        else if(p[0]&&(state_==State::PairLink||state_==State::HidLink)) close(now,"Bluetooth authentication failed",false);
        else if(!p[0]&&state_==State::HidLink) {hidAuthenticated_=true;openHid(control_,0x11);}
      }
      break;
    case 0x05: // disconnection complete
      if(n>=4&&le16(p+1)==handle_) {
        if(state_==State::ProbeLink||state_==State::ProbeClosing){
          if(p[0]){probeHciStatus_=p[0];fail("Power probe disconnection failed; restart required");break;}
          probeDisconnectReason_=p[3];
          if(state_==State::ProbeClosing)finishProbe(now,probeResult_,result_);
          else finishProbe(now,"remote_disconnected","Power probe: host disconnected");
          break;
        }
        if(p[0]){
          if(powerOff_&&state_==State::PowerDisconnect)close(now,"Power Off disconnect failed; disconnecting normally",false);
          else fail("Bluetooth disconnection failed");
          break;
        }
        if(state_==State::PowerDisconnect&&p[3]==0x16&&autoA_){clearLink();state_=State::WakeDelay;since_=now;result_="Waiting before A";autoA_=false;}
        else if(state_==State::PowerDisconnect) {
          if(powerOff_)finish(p[3]==0x16?"Power Off sent (console state unknown)":"Power Off not confirmed; console state unknown");
          else finish(p[3]==0x16?"Power sent (console state unknown)":"Power not confirmed; console state unknown");
        }
        else if(state_==State::HidLink&&powerOff_)finish("Power Off disconnected before completion");
        else if(state_==State::PairLink)finish(pairStored_?"Pairing saved":"Pairing disconnected before completion");
        else finish(result_);
      }break;
    case 0x13: // ACL credit replenishment
      if(n>=1&&size_t(p[0])*4+1<=n) {
        for(unsigned i=0;i<p[0];++i) if((le16(p+1+4*i)&0x0fff)==handle_) aclCredit_=uint16_t(std::min<unsigned>(aclCapacity_,unsigned(aclCredit_)+le16(p+3+4*i)));
      }break;
    case 0x10: fail("Bluetooth controller hardware error");break;
    default:break;
    }
  }
  void sendL2(uint16_t cid,const Bytes &data) {
    if(!connected()||!cid||!aclMtu_)return;
    Bytes payload;le(payload,uint16_t(data.size()));le(payload,cid);append(payload,data);
    for(size_t off=0;off<payload.size();) {
      if(acl_.size()>=48){fail("Bluetooth ACL queue overflow");return;}
      size_t count=std::min<size_t>(aclMtu_,payload.size()-off);
      Bytes f{2};le(f,uint16_t(handle_|(off?0x1000:0x2000)));le(f,uint16_t(count));
      f.insert(f.end(),payload.begin()+off,payload.begin()+off+count);acl_.push_back(std::move(f));off+=count;
    }
  }
  void sig(uint8_t code,uint8_t id,const Bytes &p){sendL2(1,signal(code,id,p));}
  Channel *channel(uint16_t cid) {for(auto *c:{&sdp_,&control_,&interrupt_})if(c->local==cid)return c;return nullptr;}
  Channel *psm(uint16_t p) {return p==1?&sdp_:p==0x11?&control_:p==0x13?&interrupt_:nullptr;}
  void signals(const Bytes &p,uint32_t now) {
    for(size_t off=0;off+4<=p.size();) {
      const auto code=p[off],id=p[off+1];const auto n=le16(p.data()+off+2);off+=4;
      if(!id||off+n>p.size())return;
      const uint8_t *v=p.data()+off;off+=n;Bytes r;
      if(code==2&&n==4) {
        Channel *c=psm(le16(v));const auto remote=le16(v+2);const bool accept=c&&!c->remote&&remote>=0x40;
        le(r,accept?c->local:0);le(r,remote);le(r,accept?0:2);le(r,0);sig(3,id,r);
        if(accept){c->remote=remote;Bytes cfg;le(cfg,remote);le(cfg,0);append(cfg,{1,2,0xa0,0x02});sig(4,nextId(),cfg);}
      } else if(code==3&&n==8&&state_==State::HidLink) {
        Channel *c=channel(le16(v+2));if(!c||c->remote)continue;
        if(le16(v+4)==1)continue;
        if(le16(v+4)!=0||le16(v)<0x40){close(now,"HID channel rejected",false);return;}
        c->remote=le16(v);Bytes cfg;le(cfg,c->remote);le(cfg,0);append(cfg,{1,2,0xa0,0x02});sig(4,nextId(),cfg);
        if(c==&control_)openHid(interrupt_,0x13);
      } else if(code==4&&n>=4) {
        Channel *c=channel(le16(v));if(!c||!c->remote)continue;
        // The response source CID is the peer channel identifier.
        le(r,c->remote);le(r,0);le(r,0);sig(5,id,r);c->peerConfigured=true;
        if(interruptReady()) {sendL2(interrupt_.remote,reports_.neutral());maybeSave(now);}
      } else if(code==5&&n>=6) {
        Channel *c=channel(le16(v));
        if(c&&le16(v+4)==0){c->configured=true;if(interruptReady()){sendL2(interrupt_.remote,reports_.neutral());maybeSave(now);}}
      } else if(code==6&&n==4) {
        Channel *c=channel(le16(v));if(c&&c->remote==le16(v+2)) {
          sig(7,id,Bytes(v,v+n));c->remote=0;c->configured=c->peerConfigured=false;
        }
      } else if(code==8) sig(9,id,Bytes(v,v+n));
      else if(code==10&&n==2) {const auto type=le16(v);le(r,type);le(r,1);sig(11,id,r);}
      else if(code!=0&&code!=1&&code!=3&&code!=5&&code!=7&&code!=9&&code!=11) {le(r,0);sig(1,id,r);}
    }
  }
  void receiveAcl(const uint8_t *p,size_t n,uint32_t now) {
    if((state_!=State::PairLink&&state_!=State::HidLink&&state_!=State::ProbeLink)||n<5||!connected()||le16(p+3)!=n-5)return;
    const auto flags=le16(p+1);if((flags&0xfff)!=handle_)return;
    if((flags&0x3000)!=0x1000) {
      if(n<9)return;
      receiveExpected_=size_t(le16(p+5))+4;
      if(receiveExpected_>1024){receive_.clear();receiveExpected_=0;return;}
      receive_.assign(p+5,p+n);
    } else if(receiveExpected_) receive_.insert(receive_.end(),p+5,p+n);
    if(receive_.size()>receiveExpected_){receive_.clear();receiveExpected_=0;return;}
    if(!receiveExpected_||receive_.size()!=receiveExpected_)return;
    const uint16_t cid=le16(receive_.data()+2);
    Bytes data(receive_.begin()+4,receive_.end());receive_.clear();receiveExpected_=0;
    if(state_==State::ProbeLink){
      if(cid==1)probeSignals(data,now);
      return; // no HID or SDP processing during a power probe
    }
    if(cid==1)signals(data,now);
    else if(cid==sdp_.local&&sdp_.remote){const auto r=sdp(data);if(!r.empty())sendL2(sdp_.remote,r);}
    else if(cid==control_.local||cid==interrupt_.local) {
      if(cid==control_.local&&data.size()&&data[0]==0x71) {close(now,"Host removed pairing",false);return;}
      if(cid==control_.local&&data.size()&&data[0]==0x52)sendL2(control_.remote,{0x00});
      if(data.size()>=3&&(data[0]==0xa2||data[0]==0x52)&&interruptReady()) {
        for(const auto &r:reports_.output(data))sendL2(interrupt_.remote,r);
        gotHidOutput_=true;maybeSave(now);
      }
    }
  }
};
} // namespace wii
