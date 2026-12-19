// SPDX-License-Identifier: GPL-3.0-only
// Original implementation of the documented Wii Remote wire protocol. See NOTICE.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>
#include <utility>
#include <initializer_list>

namespace wii {
using Bytes = std::vector<uint8_t>;
inline uint16_t le16(const uint8_t *p) { return uint16_t(p[0]) | uint16_t(p[1]) << 8; }
inline uint16_t be16(const uint8_t *p) { return uint16_t(p[0]) << 8 | uint16_t(p[1]); }
inline uint32_t be32(const uint8_t *p) { return uint32_t(be16(p)) << 16 | be16(p+2); }
inline void le(Bytes &v, uint16_t n) { v.push_back(uint8_t(n)); v.push_back(uint8_t(n>>8)); }
inline void be(Bytes &v, uint16_t n) { v.push_back(uint8_t(n>>8)); v.push_back(uint8_t(n)); }
inline void append(Bytes &v, const Bytes &b) { v.insert(v.end(), b.begin(), b.end()); }
inline Bytes u8(uint8_t n) { return {0x08,n}; }
inline Bytes u16(uint16_t n) { Bytes b{0x09}; be(b,n); return b; }
inline Bytes u32(uint32_t n) { Bytes b{0x0a}; be(b,uint16_t(n>>16)); be(b,uint16_t(n)); return b; }
inline Bytes uuid(uint16_t n) { Bytes b{0x19}; be(b,n); return b; }
inline Bytes sized(uint8_t type, const Bytes &v) {
  Bytes b;
  if (v.size()<256) b={uint8_t(type|5),uint8_t(v.size())};
  else { b={uint8_t(type|6)}; be(b,uint16_t(v.size())); }
  append(b,v); return b;
}
inline Bytes seq(const Bytes &v) { return sized(0x30,v); }
inline Bytes str(const char *s) { return sized(0x20,Bytes(s,s+std::strlen(s))); }
inline Bytes boolean(bool b) { return {0x28,uint8_t(b)}; }
inline Bytes joined(std::initializer_list<Bytes> v) { Bytes b; for(const auto &x:v) append(b,x); return b; }
inline Bytes command(uint16_t op, const Bytes &p) {
  Bytes b{1}; le(b,op); b.push_back(uint8_t(p.size())); append(b,p); return b;
}
// Addresses throughout HCI/persistence use Bluetooth wire byte order.
using Address = std::array<uint8_t,6>;
struct Bond {
  uint32_t version=1;
  Address address{};
  std::array<uint8_t,16> key{};
  bool valid() const {
    return version==1 && std::any_of(address.begin(),address.end(),[](uint8_t n){return n!=0;})
      && std::any_of(key.begin(),key.end(),[](uint8_t n){return n!=0;});
  }
};
inline Bytes createConnection(const Address &address) {
  Bytes p(address.begin(),address.end());
  append(p,{0x18,0xcc,0x01,0x00,0x00,0x00,0x01}); // packet types, page scan repetition mode 1, no clock hint, allow role switch
  return command(0x0405,p);
}
inline Bytes disconnect(uint16_t handle, bool power) {
  Bytes p; le(p,handle); p.push_back(power?0x15:0x13);
  return command(0x0406,p);
}
inline Bytes pinReply(const Address &address) {
  Bytes p(address.begin(),address.end()); p.push_back(6);
  p.insert(p.end(),address.begin(),address.end()); p.resize(23,0);
  return command(0x040d,p);
}
inline Bytes keyReply(const Bond &bond) {
  Bytes p(bond.address.begin(),bond.address.end()); p.insert(p.end(),bond.key.begin(),bond.key.end());
  return command(0x040b,p);
}

// Vendor-defined HID reports: IDs and sizes, not a copied Nintendo descriptor.
inline Bytes reportDescriptor() {
  Bytes b{0x06,0x00,0xff,0x09,0x01,0xa1,0x01,0x15,0x00,0x26,0xff,0x00,0x75,0x08};
  constexpr uint8_t out[]={0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17,0x18,0x19,0x1a};
  constexpr uint8_t olen[]={1,1,2,1,1,1,21,6,21,1,1};
  constexpr uint8_t in[]={0x20,0x21,0x22,0x30,0x31,0x32,0x33,0x34,0x35,0x36,0x37,0x3d,0x3e,0x3f};
  constexpr uint8_t ilen[]={6,21,4,2,5,10,17,21,21,21,21,21,21,21};
  for(size_t i=0;i<sizeof(out);++i) append(b,{0x85,out[i],0x09,0x01,0x95,olen[i],0x91,0x02});
  for(size_t i=0;i<sizeof(in);++i) append(b,{0x85,in[i],0x09,0x01,0x95,ilen[i],0x81,0x02});
  b.push_back(0xc0); return b;
}
using Attribute = std::pair<uint16_t,Bytes>;
inline Bytes proto(uint16_t psm, bool hid) {
  Bytes v=seq(joined({uuid(0x0100),u16(psm)}));
  if(hid) append(v,seq(uuid(0x0011)));
  return seq(v);
}
inline std::vector<Attribute> attributes(bool pnp) {
  if(pnp) return {{0x0000,u32(0x10001)},{0x0001,seq(uuid(0x1200))},
    {0x0005,seq(uuid(0x1002))},{0x0009,seq(seq(joined({uuid(0x1200),u16(0x0100)})))},
    {0x0200,u16(0x0100)},{0x0201,u16(0x057e)},{0x0202,u16(0x0306)},
    {0x0203,u16(0x0100)},{0x0204,boolean(true)},{0x0205,u16(2)}};
  return {{0x0000,u32(0x10000)},{0x0001,seq(uuid(0x1124))},{0x0004,proto(0x11,true)},
    {0x0005,seq(uuid(0x1002))},{0x0006,seq(joined({u16(0x656e),u16(106),u16(0x0100)}))},
    {0x0009,seq(seq(joined({uuid(0x1124),u16(0x0100)})))},{0x000d,seq(proto(0x13,true))},
    {0x0100,str("Nintendo RVL-CNT-01")},{0x0101,str("Wii Remote protocol")},{0x0102,str("BRUNOsys")},
    {0x0200,u16(0x0100)},{0x0201,u16(0x0111)},{0x0202,u8(0x04)},{0x0203,u8(0x21)},
    {0x0204,boolean(true)},{0x0205,boolean(true)},
    {0x0206,seq(seq(joined({u8(0x22),sized(0x20,reportDescriptor())})))},
    {0x0207,seq(seq(joined({u16(0x0409),u16(0x0100)})))},{0x0208,boolean(false)},
    {0x0209,boolean(true)},{0x020a,boolean(true)},{0x020b,u16(0x0100)},
    {0x020c,u16(0x0c80)},{0x020d,boolean(false)},{0x020e,boolean(true)}};
}
struct Element { uint8_t type=0; const uint8_t *p=nullptr; size_t n=0; };
inline bool element(const uint8_t *&p,const uint8_t *end,Element &e) {
  if(p==end) return false;
  const uint8_t h=*p++; const unsigned s=h&7;
  size_t n=0;
  if(s<5) n=(h>>3)?size_t(1)<<s:0;
  else {
    const unsigned k=1u<<(s-5);
    if(size_t(end-p)<k) return false;
    for(unsigned i=0;i<k;++i) n=(n<<8)|*p++;
  }
  if(n>size_t(end-p)) return false;
  e={uint8_t(h>>3),p,n}; p+=n; return true;
}
inline bool searchPattern(const Element &e,bool &hid,bool &pnp) {
  if(e.type!=6) return false;
  const uint8_t *p=e.p,*end=p+e.n;
  bool any=false; hid=true; pnp=true;
  while(p<end) {
    Element u; if(!element(p,end,u)||u.type!=3) return false;
    uint32_t id=0;
    if(u.n==2) id=be16(u.p);
    else if(u.n==4) id=be32(u.p);
    else return false;
    hid &= id==0x1124 || id==0x1002; pnp &= id==0x1200 || id==0x1002; any=true;
  }
  return any;
}
inline bool attributeList(const Element &e,std::vector<std::pair<uint16_t,uint16_t>> &ranges) {
  if(e.type!=6) return false;
  const uint8_t *p=e.p,*end=p+e.n;
  while(p<end) {
    Element a; if(!element(p,end,a)||a.type!=1) return false;
    if(a.n==2) ranges.emplace_back(be16(a.p),be16(a.p));
    else if(a.n==4 && be16(a.p)<=be16(a.p+2)) ranges.emplace_back(be16(a.p),be16(a.p+2));
    else return false;
  }
  return !ranges.empty();
}
inline Bytes selectedAttributes(bool pnp,const std::vector<std::pair<uint16_t,uint16_t>> &ranges) {
  Bytes b;
  for(const auto &a:attributes(pnp)) {
    if(std::any_of(ranges.begin(),ranges.end(),[&](const auto &r){return a.first>=r.first&&a.first<=r.second;})) {
      append(b,u16(a.first)); append(b,a.second);
    }
  }
  return seq(b);
}
inline Bytes sdpReply(uint8_t code,uint16_t tid,const Bytes &body) {
  Bytes b{code}; be(b,tid); be(b,uint16_t(body.size())); append(b,body); return b;
}
inline Bytes sdp(const Bytes &request) {
  if(request.size()<5) return {};
  const uint16_t tid=be16(request.data()+1);
  auto error=[&](uint16_t e){Bytes b;be(b,e);return sdpReply(1,tid,b);};
  if(be16(request.data()+3)!=request.size()-5) return error(4);
  const uint8_t *p=request.data()+5,*end=request.data()+request.size();
  const uint8_t kind=request[0];
  bool hid=false,pnp=false; Element e;
  if(kind==2||kind==6) {
    if(!element(p,end,e)||!searchPattern(e,hid,pnp)) return error(3);
  } else if(kind==4) {
    if(end-p<4) return error(3);
    const auto handle=be32(p); p+=4; hid=handle==0x10000; pnp=handle==0x10001;
    if(!hid&&!pnp) return error(2);
  } else return error(3);
  if(end-p<2) return error(3);
  const auto max=be16(p); p+=2; if(!max) return error(3);
  std::vector<std::pair<uint16_t,uint16_t>> ranges;
  if(kind!=2&&(!element(p,end,e)||!attributeList(e,ranges))) return error(3);
  if(p==end) return error(3);
  size_t offset=0;
  if(*p==0 && end-p==1) {}
  else if(*p==2&&end-p==3) offset=be16(p+1);
  else return error(5);
  Bytes b;
  if(kind==2) {
    std::vector<uint32_t> handles;
    if(hid) handles.push_back(0x10000);
    if(pnp) handles.push_back(0x10001);
    if(offset>handles.size()) return error(5);
    const size_t n=std::min<size_t>(max,handles.size()-offset);
    be(b,uint16_t(handles.size())); be(b,uint16_t(n));
    for(size_t i=offset;i<offset+n;++i) { be(b,uint16_t(handles[i]>>16)); be(b,uint16_t(handles[i])); }
    offset+=n; if(offset<handles.size()) { b.push_back(2);be(b,uint16_t(offset)); } else b.push_back(0);
    return sdpReply(3,tid,b);
  }
  Bytes all;
  if(hid) append(all,selectedAttributes(false,ranges));
  if(pnp) append(all,selectedAttributes(true,ranges));
  if(kind==6) all=seq(all);
  if(offset>all.size()) return error(5);
  // Keep responses below the default L2CAP MTU; continuation tokens are offsets.
  const size_t n=std::min({size_t(max),size_t(160),all.size()-offset});
  be(b,uint16_t(n)); b.insert(b.end(),all.begin()+offset,all.begin()+offset+n);
  offset+=n; if(offset<all.size()) { b.push_back(2);be(b,uint16_t(offset)); } else b.push_back(0);
  return sdpReply(kind==4?5:7,tid,b);
}
inline Bytes l2capPacket(uint16_t handle,uint16_t cid,const Bytes &payload) {
  Bytes b{2};le(b,uint16_t(handle|0x2000));le(b,uint16_t(payload.size()+4));
  le(b,uint16_t(payload.size()));le(b,cid);append(b,payload);return b;
}
inline Bytes signal(uint8_t code,uint8_t id,const Bytes &p) {
  Bytes b{code,id};le(b,uint16_t(p.size()));append(b,p);return b;
}

// Synthetic accelerometer calibration, not bytes copied from a real remote.
inline uint8_t eepromByte(uint32_t address) {
  constexpr std::array<uint8_t,9> calibration{0x80,0x80,0x80,0,0xa0,0xa0,0xa0,0,0};
  for(uint32_t base:{0x16u,0x20u}) {
    if(address>=base&&address<base+10) {
      const auto i=address-base;
      if(i<calibration.size())return calibration[i];
      uint8_t sum=0x55;for(auto v:calibration)sum=uint8_t(sum+v);return sum;
    }
  }
  return 0;
}

// Minimal headless remote reports for synchronization; no motion/IR/gameplay.
class Reports {
  uint8_t leds=0,mode=0x30;
public:
  void reset(){leds=0;mode=0x30;}
  Bytes neutral() const {
    const uint8_t count=mode==0x30?2:mode==0x31?5:mode==0x32?10:mode==0x33?17:21;
    Bytes b{0xa1,mode}; b.resize(2+count,0);
    if(mode==0x31||mode==0x33||mode==0x35||mode==0x37) b[4]=b[5]=b[6]=0x80;
    return b;
  }
  std::vector<Bytes> output(const Bytes &b) {
    if(b.size()<3 || (b[0]!=0xa2 && b[0]!=0x52)) return {};
    const uint8_t id=b[1],flags=b[2]; 
    auto ack=[&](uint8_t error){return std::vector<Bytes>{{0xa1,0x22,0,0,id,error}};};
    if(id==0x15) return {{0xa1,0x20,0,0,leds,0,0,0xc0}};
    if(id==0x11) leds=flags&0xf0;
    if(id==0x12) {
      if(b.size()<4) return ack(7);
      if(b[3]<0x30||b[3]>0x37) return ack(7);
      mode=b[3];
    }
    if(id==0x17) {
      if(b.size()<8) return ack(7);
      const uint32_t addr=uint32_t(b[3])<<16|uint32_t(b[4])<<8|b[5];
      const uint16_t n=be16(b.data()+6);
      if(!n||n>128) return ack(7);
      std::vector<Bytes> replies;
      const bool eeprom=(flags&0x04)==0;
      for(uint16_t offset=0;offset<n;offset+=16) {
        const auto count=std::min<uint16_t>(16,n-offset);
        const uint32_t a=addr+offset;
        Bytes r{0xa1,0x21,0,0,uint8_t(((count-1)<<4)|(eeprom?0:8)),uint8_t(a>>8),uint8_t(a)};
        r.resize(23,0xff);
        if(eeprom) for(uint16_t i=0;i<count;++i) r[7+i]=eepromByte(a+i);
        replies.push_back(r);
      }
      return replies;
    }
    if(id==0x16) return ack(0);
    if(id>=0x10&&id<=0x1a) return (flags&2)?ack(0):std::vector<Bytes>{};
    return ack(7);
  }
};
} // namespace wii
