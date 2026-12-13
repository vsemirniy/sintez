// SINTEZ | C++17 polyphonic synthesizer
#pragma once
#include <algorithm>

// ---- preset_formats.h ----

// Stage 7: Spire preset/bank reader and writer in C++ (no Python at run time). Same signatures, schemas, limits and
// refusals as spirebridge/formats.py (validated reference): unknown schemas are reported, never guessed into values.
// Readers: ZIP (stored/deflate, nested <= 4), SBF 0920 bank, raw legacy SPF and name-only SPF placeholders, VST FXP/FXB
// (chunk FPCh/FBCh, parameter FxCk/FxBk), AU .aupreset (XML plist; binary plist through CoreFoundation on Apple),
// native-state JSON / SPF2 JSON, base64 raw-deflate native state. Writers: FXP (chunk), .aupreset (XML), SPF2 JSON.
// Off the audio thread only. Requires zlib (-lz); on Apple, CoreFoundation for binary plists.

// ---- mini_json.h ----

// Minimal JSON for Spire preset/state files (stage 7). Objects keep key order; integers and floats stay distinct.
// dump() matches Python json.dumps(..., separators=(',',':'), ensure_ascii=False) for the values this parser produces:
// floats use the shortest round-trip repr (Python float.__repr__), integers print as integers.
// Off the audio thread only (allocates).
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>
namespace spirebridge { namespace json {
struct Value {
 enum Type {Null,Bool,Integer,Float,String,Array,Object} type=Null;
 bool b=false;long long i=0;double d=0;std::string s;
 std::vector<Value> items;std::vector<std::pair<std::string,Value>> fields;
 bool isNumber()const{return type==Integer||type==Float;}
 double number()const{return type==Integer?double(i):d;}
 const Value*get(const char*key)const{if(type!=Object)return nullptr;for(const auto&f:fields)if(f.first==key)return &f.second;return nullptr;}
 Value*get(const char*key){if(type!=Object)return nullptr;for(auto&f:fields)if(f.first==key)return &f.second;return nullptr;}
 Value&set(const std::string&key,Value v){for(auto&f:fields)if(f.first==key){f.second=std::move(v);return f.second;}fields.emplace_back(key,std::move(v));return fields.back().second;}
 static Value str(std::string v){Value x;x.type=String;x.s=std::move(v);return x;}
 static Value real(double v){Value x;x.type=Float;x.d=v;return x;}
 static Value integer(long long v){Value x;x.type=Integer;x.i=v;return x;}
 static Value array(){Value x;x.type=Array;return x;}
};
class Parser {
 const char*p_;const char*end_;int depth_=0;std::string error_;
 bool fail(const char*m){if(error_.empty())error_=m;return false;}
 void ws(){while(p_<end_&&(*p_==' '||*p_=='\t'||*p_=='\n'||*p_=='\r'))p_++;}
 static void utf8(std::string&o,unsigned c){if(c<0x80)o+=char(c);else if(c<0x800){o+=char(0xC0|(c>>6));o+=char(0x80|(c&63));}
  else if(c<0x10000){o+=char(0xE0|(c>>12));o+=char(0x80|((c>>6)&63));o+=char(0x80|(c&63));}
  else{o+=char(0xF0|(c>>18));o+=char(0x80|((c>>12)&63));o+=char(0x80|((c>>6)&63));o+=char(0x80|(c&63));}}
 bool hex4(unsigned&v){if(end_-p_<4)return fail("truncated \\u escape");v=0;for(int k=0;k<4;k++){char c=*p_++;v<<=4;if(c>='0'&&c<='9')v|=c-'0';else if(c>='a'&&c<='f')v|=c-'a'+10;else if(c>='A'&&c<='F')v|=c-'A'+10;else return fail("bad \\u escape");}return true;}
 bool string(std::string&o){p_++;while(p_<end_){char c=*p_++;if(c=='"')return true;if((unsigned char)c<0x20)return fail("control character in string");
   if(c!='\\'){o+=c;continue;}if(p_>=end_)return fail("truncated escape");char e=*p_++;
   switch(e){case '"':o+='"';break;case '\\':o+='\\';break;case '/':o+='/';break;case 'b':o+='\b';break;case 'f':o+='\f';break;case 'n':o+='\n';break;case 'r':o+='\r';break;case 't':o+='\t';break;
    case 'u':{unsigned v;if(!hex4(v))return false;if(v>=0xD800&&v<0xDC00&&end_-p_>=6&&p_[0]=='\\'&&p_[1]=='u'){const char*save=p_;p_+=2;unsigned w;if(!hex4(w))return false;if(w>=0xDC00&&w<0xE000)v=0x10000+((v-0xD800)<<10)+(w-0xDC00);else p_=save;}utf8(o,v);break;}
    default:return fail("bad escape");}}
  return fail("unterminated string");}
 bool number(Value&v){const char*s=p_;bool real=false;if(p_<end_&&*p_=='-')p_++;if(p_>=end_||!(*p_>='0'&&*p_<='9'))return fail("bad number");
  if(*p_=='0')p_++;else while(p_<end_&&*p_>='0'&&*p_<='9')p_++;
  if(p_<end_&&*p_=='.'){real=true;p_++;if(p_>=end_||!(*p_>='0'&&*p_<='9'))return fail("bad fraction");while(p_<end_&&*p_>='0'&&*p_<='9')p_++;}
  if(p_<end_&&(*p_=='e'||*p_=='E')){real=true;p_++;if(p_<end_&&(*p_=='+'||*p_=='-'))p_++;if(p_>=end_||!(*p_>='0'&&*p_<='9'))return fail("bad exponent");while(p_<end_&&*p_>='0'&&*p_<='9')p_++;}
  std::string text(s,p_);if(real){v.type=Value::Float;v.d=std::strtod(text.c_str(),nullptr);}
  else{errno=0;long long x=std::strtoll(text.c_str(),nullptr,10);if(errno)return fail("integer out of range");v.type=Value::Integer;v.i=x;}return true;}
 bool value(Value&v){if(++depth_>64)return fail("nesting too deep");ws();if(p_>=end_)return fail("unexpected end");char c=*p_;bool ok;
  if(c=='{'){v.type=Value::Object;p_++;ws();if(p_<end_&&*p_=='}'){p_++;ok=true;}else{ok=true;while(ok){ws();if(p_>=end_||*p_!='"'){ok=fail("expected key");break;}std::string k;if(!string(k)){ok=false;break;}ws();if(p_>=end_||*p_!=':'){ok=fail("expected ':'");break;}p_++;Value x;if(!value(x)){ok=false;break;}
    bool dup=false;for(auto&f:v.fields)if(f.first==k){f.second=std::move(x);dup=true;break;}if(!dup)v.fields.emplace_back(std::move(k),std::move(x)); /* Python: last duplicate wins, first position kept */
    ws();if(p_<end_&&*p_==','){p_++;continue;}if(p_<end_&&*p_=='}'){p_++;break;}ok=fail("expected ',' or '}'");}}}
  else if(c=='['){v.type=Value::Array;p_++;ws();if(p_<end_&&*p_==']'){p_++;ok=true;}else{ok=true;while(ok){Value x;if(!value(x)){ok=false;break;}v.items.push_back(std::move(x));ws();if(p_<end_&&*p_==','){p_++;continue;}if(p_<end_&&*p_==']'){p_++;break;}ok=fail("expected ',' or ']'");}}}
  else if(c=='"'){v.type=Value::String;ok=string(v.s);}
  else if(end_-p_>=4&&!std::strncmp(p_,"true",4)){v.type=Value::Bool;v.b=true;p_+=4;ok=true;}
  else if(end_-p_>=5&&!std::strncmp(p_,"false",5)){v.type=Value::Bool;p_+=5;ok=true;}
  else if(end_-p_>=4&&!std::strncmp(p_,"null",4)){v.type=Value::Null;p_+=4;ok=true;}
  else if(c=='N'&&end_-p_>=3&&!std::strncmp(p_,"NaN",3)){v.type=Value::Float;v.d=NAN;p_+=3;ok=true;} /* Python json accepts NaN/Infinity */
  else if(c=='I'&&end_-p_>=8&&!std::strncmp(p_,"Infinity",8)){v.type=Value::Float;v.d=INFINITY;p_+=8;ok=true;}
  else if(c=='-'&&end_-p_>=9&&!std::strncmp(p_,"-Infinity",9)){v.type=Value::Float;v.d=-INFINITY;p_+=9;ok=true;}
  else ok=number(v);
  depth_--;return ok;}
 public:
 bool parse(const char*data,size_t size,Value&out){p_=data;end_=data+size;error_.clear();depth_=0;out=Value{};if(!value(out))return false;ws();if(p_!=end_)return fail("trailing data after JSON value");return true;}
 const std::string&error()const{return error_;}
};
// Python float.__repr__: shortest digits that round-trip; fixed notation for 1e-4 <= |x| < 1e16, else exponent.
inline std::string pythonFloatRepr(double x){
 if(std::isnan(x))return "NaN";if(std::isinf(x))return x>0?"Infinity":"-Infinity";if(x==0)return std::signbit(x)?"-0.0":"0.0";
 // Shortest digit string that reads back as x; among those of that length the one closest to x (Python repr / dtoa mode 0).
 // printf gives the correctly rounded string per length; the neighbours in the last digit can also round-trip at a
 // binary-exponent boundary (e.g. 2^-24: 16 digits ...063, while ...062 reads back as the lower neighbour).
 const bool neg=std::signbit(x);const double ax=std::fabs(x);std::string digits;int exp10=0;
 for(int prec=1;prec<=17&&digits.empty();prec++){char buf[48];std::snprintf(buf,sizeof buf,"%.*e",prec-1,ax);std::string m(buf);size_t e=m.find('e');const int ex=std::atoi(m.c_str()+e+1);
  std::string d;for(size_t k=0;k<e;k++)if(m[k]!='.')d+=m[k];
  auto value=[&](const std::string&ds,int ee){std::string t=ds.substr(0,1)+"."+ds.substr(1)+"e"+std::to_string(ee);return std::strtod(t.c_str(),nullptr);};
  auto bump=[&](std::string ds,int ee,int dir,std::string&out,int&oe){ // +-1 in the last digit, with carry/borrow
   int k=int(ds.size())-1;if(dir>0){while(k>=0&&ds[size_t(k)]=='9'){ds[size_t(k)]='0';k--;}if(k<0){ds="1"+ds.substr(0,ds.size()-1);ee++;}else ds[size_t(k)]++;}
   else{while(k>=0&&ds[size_t(k)]=='0'){ds[size_t(k)]='9';k--;}if(k<0)return false;ds[size_t(k)]--;if(ds[0]=='0'){if(ds.size()==1)return false;ds=ds.substr(1)+"9";ee--;}}
   out=ds;oe=ee;return true;};
  std::string best;int bestE=0;double bestDist=INFINITY;
  auto consider=[&](const std::string&ds,int ee){const double v=value(ds,ee);if(v!=ax)return;const long double dist=std::fabs((long double)std::strtold((ds.substr(0,1)+"."+ds.substr(1)+"e"+std::to_string(ee)).c_str(),nullptr)-(long double)ax);
   if(dist<bestDist){bestDist=double(dist);best=ds;bestE=ee;}};
  consider(d,ex);std::string o;int oe;if(bump(d,ex,1,o,oe))consider(o,oe);if(bump(d,ex,-1,o,oe))consider(o,oe);
  if(!best.empty()){digits=best;exp10=bestE;}}
 while(digits.size()>1&&digits.back()=='0')digits.pop_back();
 std::string out=neg?"-":"";
 if(exp10>=-5&&exp10<16){ // Python repr uses 'r' format: fixed when -4 <= exp10 < 16
  if(exp10< -4){}
  if(exp10>=-4){
   if(exp10>=int(digits.size())-1){out+=digits;out.append(size_t(exp10-(int(digits.size())-1)),'0');out+=".0";}
   else if(exp10>=0){out+=digits.substr(0,size_t(exp10+1));out+='.';out+=digits.substr(size_t(exp10+1));}
   else{out+="0.";out.append(size_t(-exp10-1),'0');out+=digits;}
   return out;}
 }
 out+=digits.substr(0,1);if(digits.size()>1){out+='.';out+=digits.substr(1);}
 char ex[8];std::snprintf(ex,sizeof ex,"e%c%02d",exp10<0?'-':'+',exp10<0?-exp10:exp10);out+=ex;return out;
}
inline void dumpString(std::string&o,const std::string&s){o+='"';for(unsigned char c:s){switch(c){case '"':o+="\\\"";break;case '\\':o+="\\\\";break;case '\n':o+="\\n";break;case '\r':o+="\\r";break;case '\t':o+="\\t";break;case '\b':o+="\\b";break;case '\f':o+="\\f";break;
   default:if(c<0x20){char b[8];std::snprintf(b,sizeof b,"\\u%04x",c);o+=b;}else o+=char(c);}}o+='"';}
inline void dump(std::string&o,const Value&v){
 switch(v.type){case Value::Null:o+="null";break;case Value::Bool:o+=v.b?"true":"false";break;case Value::Integer:o+=std::to_string(v.i);break;
  case Value::Float:o+=pythonFloatRepr(v.d);break;case Value::String:dumpString(o,v.s);break;
  case Value::Array:o+='[';for(size_t k=0;k<v.items.size();k++){if(k)o+=',';dump(o,v.items[k]);}o+=']';break;
  case Value::Object:o+='{';for(size_t k=0;k<v.fields.size();k++){if(k)o+=',';dumpString(o,v.fields[k].first);o+=':';dump(o,v.fields[k].second);}o+='}';break;}
}
inline std::string dump(const Value&v){std::string o;dump(o,v);return o;}
}}



// ---- parameter_schema.h ----

// Generated from schema/spire_1_5_10.json (sha256 408cff420196ac321d38db5026db7185b7f38749cfee4b9348c0092b49235290) and
// schema/modulation_sources/targets_1_5_10.json and schema/native_state_template.json (sha256 4e7680cecbeb12b8528bc0ea6ef806aeb04d2d038440af158e8ead81a2c8edf1). Do not edit by hand.
namespace spirebridge { namespace schema {
inline constexpr int parameter_count=725;
struct ParameterName {const char*name;const char*nativeName;double defaultNormalized;bool defaultIsInteger;};
inline constexpr ParameterName parameters[parameter_count]={
 {"mode","mode",0.004004,false},
 {"poly","poly",0.003003,false},
 {"bend_up","bend_up",0.002002,false},
 {"bend_dn","bend_dn",0.002002,false},
 {"glide_log","glide_log",1.0,true},
 {"glide","glide",0.0,true},
 {"drift","drift",1.0,true},
 {"x-comp","x-comp",0.0,true},
 {"velocity","velocity",0.5,false},
 {"volume","volume",0.5,false},
 {"eq_band","eq_band",0.0,true},
 {"eq_power","eq_power",0.0,true},
 {"eq_low_frq","eq_low_frq",0.2,false},
 {"eq_low_Q","eq_low_Q",0.54,false},
 {"eq_low_lev","eq_low_lev",0.5,false},
 {"eq_mid_frq","eq_mid_frq",0.5,false},
 {"eq_mid_Q","eq_mid_Q",0.45,false},
 {"eq_mid_lev","eq_mid_lev",0.5,false},
 {"eq_hi_frq","eq_hi_frq",0.53,false},
 {"eq_hi_Q","eq_hi_Q",0.4,false},
 {"eq_hi_lev","eq_hi_lev",0.5,false},
 {"mix_osc1","mix_osc1",0.5,false},
 {"mix_osc2","mix_osc2",0.0,true},
 {"mix_osc3","mix_osc3",0.0,true},
 {"mix_osc4","mix_osc4",0.0,true},
 {"osc1_type","osc1_type",0.0,true},
 {"osc1_oct","osc1_oct",0.5,false},
 {"osc1_note","osc1_note",0.5,false},
 {"osc1_fine","osc1_fine",0.5,false},
 {"osc1_ctrlA","osc1_ctrlA",0.0,true},
 {"osc1_ctrlB","osc1_ctrlB",0.5,false},
 {"osc1_phase","osc1_phase",0.0,true},
 {"osc1_wave","osc1_wave",0.0,true},
 {"osc1_wtmix","osc1_wtmix",0.0,true},
 {"osc1_udet","osc1_udet",0.5,false},
 {"osc1_uwid","osc1_uwid",0.0,true},
 {"osc1_ucnt","osc1_ucnt",0.0,true},
 {"osc1_uoct","osc1_uoct",0.0,true},
 {"osc1_uden","osc1_uden",0.5,false},
 {"osc1_pan","osc1_pan",0.5,false},
 {"osc1_ana","osc1_ana",1.0,true},
 {"osc1_inv","osc1_inv",0.0,true},
 {"osc1_key","osc1_key",1.0,true},
 {"osc1_mixto","osc1_mixto",0.0,true},
 {"osc2_type","osc2_type",0.0,true},
 {"osc2_oct","osc2_oct",0.5,false},
 {"osc2_note","osc2_note",0.5,false},
 {"osc2_fine","osc2_fine",0.5,false},
 {"osc2_ctrlA","osc2_ctrlA",0.0,true},
 {"osc2_ctrlB","osc2_ctrlB",0.5,false},
 {"osc2_phase","osc2_phase",0.0,true},
 {"osc2_wave","osc2_wave",0.0,true},
 {"osc2_wtmix","osc2_wtmix",0.0,true},
 {"osc2_udet","osc2_udet",0.5,false},
 {"osc2_uwid","osc2_uwid",0.0,true},
 {"osc2_ucnt","osc2_ucnt",0.0,true},
 {"osc2_uoct","osc2_uoct",0.0,true},
 {"osc2_uden","osc2_uden",0.5,false},
 {"osc2_pan","osc2_pan",0.5,false},
 {"osc2_ana","osc2_ana",1.0,true},
 {"osc2_inv","osc2_inv",0.0,true},
 {"osc2_key","osc2_key",1.0,true},
 {"osc2_mixto","osc2_mixto",0.0,true},
 {"osc3_type","osc3_type",0.0,true},
 {"osc3_oct","osc3_oct",0.5,false},
 {"osc3_note","osc3_note",0.5,false},
 {"osc3_fine","osc3_fine",0.5,false},
 {"osc3_ctrlA","osc3_ctrlA",0.0,true},
 {"osc3_ctrlB","osc3_ctrlB",0.5,false},
 {"osc3_phase","osc3_phase",0.0,true},
 {"osc3_wave","osc3_wave",0.0,true},
 {"osc3_wtmix","osc3_wtmix",0.0,true},
 {"osc3_udet","osc3_udet",0.5,false},
 {"osc3_uwid","osc3_uwid",0.0,true},
 {"osc3_ucnt","osc3_ucnt",0.0,true},
 {"osc3_uoct","osc3_uoct",0.0,true},
 {"osc3_uden","osc3_uden",0.5,false},
 {"osc3_pan","osc3_pan",0.5,false},
 {"osc3_ana","osc3_ana",1.0,true},
 {"osc3_inv","osc3_inv",0.0,true},
 {"osc3_key","osc3_key",1.0,true},
 {"osc3_mixto","osc3_mixto",0.0,true},
 {"osc4_type","osc4_type",0.0,true},
 {"osc4_oct","osc4_oct",0.5,false},
 {"osc4_note","osc4_note",0.5,false},
 {"osc4_fine","osc4_fine",0.5,false},
 {"osc4_ctrlA","osc4_ctrlA",0.0,true},
 {"osc4_ctrlB","osc4_ctrlB",0.5,false},
 {"osc4_phase","osc4_phase",0.0,true},
 {"osc4_wave","osc4_wave",0.0,true},
 {"osc4_wtmix","osc4_wtmix",0.0,true},
 {"osc4_udet","osc4_udet",0.5,false},
 {"osc4_uwid","osc4_uwid",0.0,true},
 {"osc4_ucnt","osc4_ucnt",0.0,true},
 {"osc4_uoct","osc4_uoct",0.0,true},
 {"osc4_uden","osc4_uden",0.5,false},
 {"osc4_pan","osc4_pan",0.5,false},
 {"osc4_ana","osc4_ana",1.0,true},
 {"osc4_inv","osc4_inv",0.0,true},
 {"osc4_key","osc4_key",1.0,true},
 {"osc4_mixto","osc4_mixto",0.0,true},
 {"flt1_type","flt1_type",0.001001,false},
 {"flt1_mode","flt1_mode",0.0,true},
 {"flt1_cut","flt1_cut",1.0,true},
 {"flt1_res","flt1_res",0.0,true},
 {"flt2_type","flt2_type",0.0,true},
 {"flt2_mode","flt2_mode",0.0,true},
 {"flt2_cut","flt2_cut",0.5,false},
 {"flt2_res","flt2_res",0.0,true},
 {"flt_rout","flt_rout",0.0,true},
 {"flt_link","flt_link",0.0,true},
 {"flt_balance","flt_balance",1.0,true},
 {"flt_keytrack","flt_keytrack",0.5,false},
 {"env1_att","env1_att",0.005,false},
 {"env1_dec","env1_dec",0.0,true},
 {"env1_sus","env1_sus",1.0,true},
 {"env1_slt","env1_slt",0.0,true},
 {"env1_sll","env1_sll",0.0,true},
 {"env1_rel","env1_rel",0.07,false},
 {"env1_att_crv","env1_att_crv",0.0,true},
 {"env1_dec_crv","env1_dec_crv",1.0,true},
 {"env1_slp_crv","env1_slp_crv",0.0,true},
 {"env1_rel_crv","env1_rel_crv",0.0,true},
 {"env1_target1","env1_target1",0.0,true},
 {"env1_amt1","env1_amt1",0.5,false},
 {"env1_vel1","env1_vel1",0.5,false},
 {"env1_target2","env1_target2",0.0,true},
 {"env1_amt2","env1_amt2",0.5,false},
 {"env1_vel2","env1_vel2",0.5,false},
 {"env2_att","env2_att",0.0,true},
 {"env2_dec","env2_dec",0.0,true},
 {"env2_sus","env2_sus",1.0,true},
 {"env2_slt","env2_slt",0.0,true},
 {"env2_sll","env2_sll",0.0,true},
 {"env2_rel","env2_rel",0.07,false},
 {"env2_att_crv","env2_att_crv",0.0,true},
 {"env2_dec_crv","env2_dec_crv",0.5,false},
 {"env2_slp_crv","env2_slp_crv",0.0,true},
 {"env2_rel_crv","env2_rel_crv",0.0,true},
 {"env2_target1","env2_target1",0.0,true},
 {"env2_amt1","env2_amt1",0.5,false},
 {"env2_vel1","env2_vel1",0.5,false},
 {"env2_target2","env2_target2",0.0,true},
 {"env2_amt2","env2_amt2",0.5,false},
 {"env2_vel2","env2_vel2",0.5,false},
 {"env3_att","env3_att",0.0,true},
 {"env3_dec","env3_dec",0.5,false},
 {"env3_sus","env3_sus",0.0,true},
 {"env3_slt","env3_slt",0.0,true},
 {"env3_sll","env3_sll",0.0,true},
 {"env3_rel","env3_rel",0.5,false},
 {"env3_att_crv","env3_att_crv",0.0,true},
 {"env3_dec_crv","env3_dec_crv",1.0,true},
 {"env3_slp_crv","env3_slp_crv",0.5,false},
 {"env3_rel_crv","env3_rel_crv",0.0,true},
 {"env3_target1","env3_target1",0.045045,false},
 {"env3_amt1","env3_amt1",0.83,false},
 {"env3_vel1","env3_vel1",0.5,false},
 {"env3_target2","env3_target2",0.0,true},
 {"env3_amt2","env3_amt2",0.5,false},
 {"env3_vel2","env3_vel2",0.5,false},
 {"env4_att","env4_att",0.0,true},
 {"env4_dec","env4_dec",0.0,true},
 {"env4_sus","env4_sus",1.0,true},
 {"env4_slt","env4_slt",0.0,true},
 {"env4_sll","env4_sll",0.0,true},
 {"env4_rel","env4_rel",0.07,false},
 {"env4_att_crv","env4_att_crv",0.0,true},
 {"env4_dec_crv","env4_dec_crv",0.5,false},
 {"env4_slp_crv","env4_slp_crv",0.0,true},
 {"env4_rel_crv","env4_rel_crv",0.0,true},
 {"env4_target1","env4_target1",0.0,true},
 {"env4_amt1","env4_amt1",0.5,false},
 {"env4_vel1","env4_vel1",0.5,false},
 {"env4_target2","env4_target2",0.0,true},
 {"env4_amt2","env4_amt2",0.5,false},
 {"env4_vel2","env4_vel2",0.5,false},
 {"lfo1_rate","lfo1_rate",0.74,false},
 {"lfo1_time","lfo1_time",0.001001,false},
 {"lfo1_sym","lfo1_sym",0.5,false},
 {"lfo1_sync","lfo1_sync",0.0,true},
 {"lfo1_mono","lfo1_mono",0.0,true},
 {"lfo1_morph","lfo1_morph",0.5,false},
 {"lfo1_phase","lfo1_phase",0.0,true},
 {"lfo1_form","lfo1_form",0.001001,false},
 {"lfo1_amp","lfo1_amp",0.5,false},
 {"lfo1_fadein","lfo1_fadein",0.0,true},
 {"lfo1_target1","lfo1_target1",0.0,true},
 {"lfo1_amt1","lfo1_amt1",0.5,false},
 {"lfo1_vel1","lfo1_vel1",0.5,false},
 {"lfo1_target2","lfo1_target2",0.0,true},
 {"lfo1_amt2","lfo1_amt2",0.5,false},
 {"lfo1_vel2","lfo1_vel2",0.5,false},
 {"lfo2_rate","lfo2_rate",0.74,false},
 {"lfo2_time","lfo2_time",0.001001,false},
 {"lfo2_sym","lfo2_sym",0.5,false},
 {"lfo2_sync","lfo2_sync",0.0,true},
 {"lfo2_mono","lfo2_mono",0.0,true},
 {"lfo2_morph","lfo2_morph",0.5,false},
 {"lfo2_phase","lfo2_phase",0.0,true},
 {"lfo2_form","lfo2_form",0.0,true},
 {"lfo2_amp","lfo2_amp",0.5,false},
 {"lfo2_fadein","lfo2_fadein",0.0,true},
 {"lfo2_target1","lfo2_target1",0.0,true},
 {"lfo2_amt1","lfo2_amt1",0.5,false},
 {"lfo2_vel1","lfo2_vel1",0.5,false},
 {"lfo2_target2","lfo2_target2",0.0,true},
 {"lfo2_amt2","lfo2_amt2",0.5,false},
 {"lfo2_vel2","lfo2_vel2",0.5,false},
 {"lfo3_rate","lfo3_rate",0.74,false},
 {"lfo3_time","lfo3_time",0.001001,false},
 {"lfo3_sym","lfo3_sym",0.5,false},
 {"lfo3_sync","lfo3_sync",0.0,true},
 {"lfo3_mono","lfo3_mono",0.0,true},
 {"lfo3_morph","lfo3_morph",0.5,false},
 {"lfo3_phase","lfo3_phase",0.0,true},
 {"lfo3_form","lfo3_form",0.001001,false},
 {"lfo3_amp","lfo3_amp",0.5,false},
 {"lfo3_fadein","lfo3_fadein",0.0,true},
 {"lfo3_target1","lfo3_target1",0.0,true},
 {"lfo3_amt1","lfo3_amt1",0.5,false},
 {"lfo3_vel1","lfo3_vel1",0.5,false},
 {"lfo3_target2","lfo3_target2",0.0,true},
 {"lfo3_amt2","lfo3_amt2",0.5,false},
 {"lfo3_vel2","lfo3_vel2",0.5,false},
 {"lfo4_rate","lfo4_rate",0.74,false},
 {"lfo4_time","lfo4_time",0.001001,false},
 {"lfo4_sym","lfo4_sym",0.5,false},
 {"lfo4_sync","lfo4_sync",0.0,true},
 {"lfo4_mono","lfo4_mono",0.0,true},
 {"lfo4_morph","lfo4_morph",0.49632,false},
 {"lfo4_phase","lfo4_phase",0.0,true},
 {"lfo4_form","lfo4_form",0.0,true},
 {"lfo4_amp","lfo4_amp",0.5,false},
 {"lfo4_fadein","lfo4_fadein",0.0,true},
 {"lfo4_target1","lfo4_target1",0.0,true},
 {"lfo4_amt1","lfo4_amt1",0.5,false},
 {"lfo4_vel1","lfo4_vel1",0.5,false},
 {"lfo4_target2","lfo4_target2",0.0,true},
 {"lfo4_amt2","lfo4_amt2",0.5,false},
 {"lfo4_vel2","lfo4_vel2",0.5,false},
 {"shp_mode","shp_mode",0.001001,false},
 {"shp_band","shp_band",0.0,true},
 {"shp_drive","shp_drive",0.0,true},
 {"shp_bit","shp_bit",1.0,true},
 {"shp_sr","shp_sr",1.0,true},
 {"shp_hicut","shp_hicut",1.0,true},
 {"shp_lowcut","shp_lowcut",0.0,true},
 {"shp_wet","shp_wet",0.0,true},
 {"shp_hq","shp_hq",1.0,true},
 {"phs_stages","phs_stages",0.003003,false},
 {"phs_freq","phs_freq",0.0,true},
 {"phs_fback","phs_fback",0.55,false},
 {"phs_spread","phs_spread",0.5,false},
 {"phs_rate","phs_rate",0.1,false},
 {"phs_depth","phs_depth",0.9,false},
 {"phs_wet","phs_wet",0.0,true},
 {"phs_pre","phs_pre",0.0,true},
 {"chr_delay","chr_delay",0.5,false},
 {"chr_mode","chr_mode",0.00600601,false},
 {"chr_fback","chr_fback",0.4,false},
 {"chr_rate","chr_rate",0.5,false},
 {"chr_depth","chr_depth",0.5,false},
 {"chr_wide","chr_wide",1.0,true},
 {"chr_hicut","chr_hicut",1.0,true},
 {"chr_lowcut","chr_lowcut",0.35,false},
 {"chr_wet","chr_wet",0.0,true},
 {"del_timeL","del_timeL",0.4,false},
 {"del_timeR","del_timeR",0.5,false},
 {"del_stimeL","del_stimeL",0.00700701,false},
 {"del_stimeR","del_stimeR",0.001001,false},
 {"del_pingpong","del_pingpong",1.0,true},
 {"del_sync","del_sync",1.0,true},
 {"del_rate","del_rate",0.2,false},
 {"del_fback","del_fback",0.5,false},
 {"del_wide","del_wide",0.0,true},
 {"del_modulate","del_modulate",0.05,false},
 {"del_color","del_color",0.5,false},
 {"del_wet","del_wet",0.0,true},
 {"rev_mode","rev_mode",0.0,true},
 {"rev_sync","rev_sync",0.0,true},
 {"rev_pretime","rev_pretime",0.0,true},
 {"rev_pretimeS","rev_pretimeS",0.00700701,false},
 {"rev_damp","rev_damp",0.15,false},
 {"rev_wide","rev_wide",1.0,true},
 {"rev_decay","rev_decay",0.635742,false},
 {"rev_color","rev_color",0.65,false},
 {"rev_wet","rev_wet",0.0,true},
 {"slot1_Src1","slot1_Src1",0.017017,false},
 {"slot1_Src2","slot1_Src2",0.0,true},
 {"slot1_Amt1","slot1_Amt1",0.5,false},
 {"slot1_Trg1","slot1_Trg1",0.0,true},
 {"slot1_Amt2","slot1_Amt2",0.5,false},
 {"slot1_Trg2","slot1_Trg2",0.0,true},
 {"slot1_Amt3","slot1_Amt3",0.5,false},
 {"slot1_Trg3","slot1_Trg3",0.0,true},
 {"slot1_Amt4","slot1_Amt4",0.5,false},
 {"slot1_Trg4","slot1_Trg4",0.0,true},
 {"slot2_Src1","slot2_Src1",0.0,true},
 {"slot2_Src2","slot2_Src2",0.0,true},
 {"slot2_Amt1","slot2_Amt1",0.5,false},
 {"slot2_Trg1","slot2_Trg1",0.0,true},
 {"slot2_Amt2","slot2_Amt2",0.5,false},
 {"slot2_Trg2","slot2_Trg2",0.0,true},
 {"slot2_Amt3","slot2_Amt3",0.5,false},
 {"slot2_Trg3","slot2_Trg3",0.0,true},
 {"slot2_Amt4","slot2_Amt4",0.5,false},
 {"slot2_Trg4","slot2_Trg4",0.0,true},
 {"slot3_Src1","slot3_Src1",0.0,true},
 {"slot3_Src2","slot3_Src2",0.0,true},
 {"slot3_Amt1","slot3_Amt1",0.5,false},
 {"slot3_Trg1","slot3_Trg1",0.0,true},
 {"slot3_Amt2","slot3_Amt2",0.5,false},
 {"slot3_Trg2","slot3_Trg2",0.0,true},
 {"slot3_Amt3","slot3_Amt3",0.5,false},
 {"slot3_Trg3","slot3_Trg3",0.0,true},
 {"slot3_Amt4","slot3_Amt4",0.5,false},
 {"slot3_Trg4","slot3_Trg4",0.0,true},
 {"slot4_Src1","slot4_Src1",0.0,true},
 {"slot4_Src2","slot4_Src2",0.0,true},
 {"slot4_Amt1","slot4_Amt1",0.5,false},
 {"slot4_Trg1","slot4_Trg1",0.0,true},
 {"slot4_Amt2","slot4_Amt2",0.5,false},
 {"slot4_Trg2","slot4_Trg2",0.0,true},
 {"slot4_Amt3","slot4_Amt3",0.5,false},
 {"slot4_Trg3","slot4_Trg3",0.0,true},
 {"slot4_Amt4","slot4_Amt4",0.5,false},
 {"slot4_Trg4","slot4_Trg4",0.0,true},
 {"slot5_Src1","slot5_Src1",0.0,true},
 {"slot5_Src2","slot5_Src2",0.0,true},
 {"slot5_Amt1","slot5_Amt1",0.5,false},
 {"slot5_Trg1","slot5_Trg1",0.0,true},
 {"slot5_Amt2","slot5_Amt2",0.5,false},
 {"slot5_Trg2","slot5_Trg2",0.0,true},
 {"slot5_Amt3","slot5_Amt3",0.5,false},
 {"slot5_Trg3","slot5_Trg3",0.0,true},
 {"slot5_Amt4","slot5_Amt4",0.5,false},
 {"slot5_Trg4","slot5_Trg4",0.0,true},
 {"slot6_Src1","slot6_Src1",0.0,true},
 {"slot6_Src2","slot6_Src2",0.0,true},
 {"slot6_Amt1","slot6_Amt1",0.5,false},
 {"slot6_Trg1","slot6_Trg1",0.0,true},
 {"slot6_Amt2","slot6_Amt2",0.5,false},
 {"slot6_Trg2","slot6_Trg2",0.0,true},
 {"slot6_Amt3","slot6_Amt3",0.5,false},
 {"slot6_Trg3","slot6_Trg3",0.0,true},
 {"slot6_Amt4","slot6_Amt4",0.5,false},
 {"slot6_Trg4","slot6_Trg4",0.0,true},
 {"slot7_Src1","slot7_Src1",0.0,true},
 {"slot7_Src2","slot7_Src2",0.0,true},
 {"slot7_Amt1","slot7_Amt1",0.5,false},
 {"slot7_Trg1","slot7_Trg1",0.0,true},
 {"slot7_Amt2","slot7_Amt2",0.5,false},
 {"slot7_Trg2","slot7_Trg2",0.0,true},
 {"slot7_Amt3","slot7_Amt3",0.5,false},
 {"slot7_Trg3","slot7_Trg3",0.0,true},
 {"slot7_Amt4","slot7_Amt4",0.5,false},
 {"slot7_Trg4","slot7_Trg4",0.0,true},
 {"slot8_Src1","slot8_Src1",0.0,true},
 {"slot8_Src2","slot8_Src2",0.0,true},
 {"slot8_Amt1","slot8_Amt1",0.5,false},
 {"slot8_Trg1","slot8_Trg1",0.0,true},
 {"slot8_Amt2","slot8_Amt2",0.5,false},
 {"slot8_Trg2","slot8_Trg2",0.0,true},
 {"slot8_Amt3","slot8_Amt3",0.5,false},
 {"slot8_Trg3","slot8_Trg3",0.0,true},
 {"slot8_Amt4","slot8_Amt4",0.5,false},
 {"slot8_Trg4","slot8_Trg4",0.0,true},
 {"slot9_Src1","slot9_Src1",0.0,true},
 {"slot9_Src2","slot9_Src2",0.0,true},
 {"slot9_Amt1","slot9_Amt1",0.5,false},
 {"slot9_Trg1","slot9_Trg1",0.0,true},
 {"slot9_Amt2","slot9_Amt2",0.5,false},
 {"slot9_Trg2","slot9_Trg2",0.0,true},
 {"slot9_Amt3","slot9_Amt3",0.5,false},
 {"slot9_Trg3","slot9_Trg3",0.0,true},
 {"slot9_Amt4","slot9_Amt4",0.5,false},
 {"slot9_Trg4","slot9_Trg4",0.0,true},
 {"slot10_Src1","slot10_Src1",0.0,true},
 {"slot10_Src2","slot10_Src2",0.0,true},
 {"slot10_Amt1","slot10_Amt1",0.5,false},
 {"slot10_Trg1","slot10_Trg1",0.0,true},
 {"slot10_Amt2","slot10_Amt2",0.5,false},
 {"slot10_Trg2","slot10_Trg2",0.0,true},
 {"slot10_Amt3","slot10_Amt3",0.5,false},
 {"slot10_Trg3","slot10_Trg3",0.0,true},
 {"slot10_Amt4","slot10_Amt4",0.5,false},
 {"slot10_Trg4","slot10_Trg4",0.0,true},
 {"slot11_Src1","slot11_Src1",0.0,true},
 {"slot11_Src2","slot11_Src2",0.0,true},
 {"slot11_Amt1","slot11_Amt1",0.5,false},
 {"slot11_Trg1","slot11_Trg1",0.0,true},
 {"slot11_Amt2","slot11_Amt2",0.5,false},
 {"slot11_Trg2","slot11_Trg2",0.0,true},
 {"slot11_Amt3","slot11_Amt3",0.5,false},
 {"slot11_Trg3","slot11_Trg3",0.0,true},
 {"slot11_Amt4","slot11_Amt4",0.5,false},
 {"slot11_Trg4","slot11_Trg4",0.0,true},
 {"slot12_Src1","slot12_Src1",0.0,true},
 {"slot12_Src2","slot12_Src2",0.0,true},
 {"slot12_Amt1","slot12_Amt1",0.5,false},
 {"slot12_Trg1","slot12_Trg1",0.0,true},
 {"slot12_Amt2","slot12_Amt2",0.5,false},
 {"slot12_Trg2","slot12_Trg2",0.0,true},
 {"slot12_Amt3","slot12_Amt3",0.5,false},
 {"slot12_Trg3","slot12_Trg3",0.0,true},
 {"slot12_Amt4","slot12_Amt4",0.5,false},
 {"slot12_Trg4","slot12_Trg4",0.0,true},
 {"slot13_Src1","slot13_Src1",0.0,true},
 {"slot13_Src2","slot13_Src2",0.0,true},
 {"slot13_Amt1","slot13_Amt1",0.5,false},
 {"slot13_Trg1","slot13_Trg1",0.0,true},
 {"slot13_Amt2","slot13_Amt2",0.5,false},
 {"slot13_Trg2","slot13_Trg2",0.0,true},
 {"slot13_Amt3","slot13_Amt3",0.5,false},
 {"slot13_Trg3","slot13_Trg3",0.0,true},
 {"slot13_Amt4","slot13_Amt4",0.5,false},
 {"slot13_Trg4","slot13_Trg4",0.0,true},
 {"slot14_Src1","slot14_Src1",0.0,true},
 {"slot14_Src2","slot14_Src2",0.0,true},
 {"slot14_Amt1","slot14_Amt1",0.5,false},
 {"slot14_Trg1","slot14_Trg1",0.0,true},
 {"slot14_Amt2","slot14_Amt2",0.5,false},
 {"slot14_Trg2","slot14_Trg2",0.0,true},
 {"slot14_Amt3","slot14_Amt3",0.5,false},
 {"slot14_Trg3","slot14_Trg3",0.0,true},
 {"slot14_Amt4","slot14_Amt4",0.5,false},
 {"slot14_Trg4","slot14_Trg4",0.0,true},
 {"slot15_Src1","slot15_Src1",0.0,true},
 {"slot15_Src2","slot15_Src2",0.0,true},
 {"slot15_Amt1","slot15_Amt1",0.5,false},
 {"slot15_Trg1","slot15_Trg1",0.0,true},
 {"slot15_Amt2","slot15_Amt2",0.5,false},
 {"slot15_Trg2","slot15_Trg2",0.0,true},
 {"slot15_Amt3","slot15_Amt3",0.5,false},
 {"slot15_Trg3","slot15_Trg3",0.0,true},
 {"slot15_Amt4","slot15_Amt4",0.5,false},
 {"slot15_Trg4","slot15_Trg4",0.0,true},
 {"osc1_mute","osc1_mute",0.0,true},
 {"osc2_mute","osc2_mute",0.0,true},
 {"osc3_mute","osc3_mute",0.0,true},
 {"osc4_mute","osc4_mute",0.0,true},
 {"stp1_start1","stp1_start1",1.0,true},
 {"stp1_start2","stp1_start2",1.0,true},
 {"stp1_start3","stp1_start3",1.0,true},
 {"stp1_start4","stp1_start4",1.0,true},
 {"stp1_start5","stp1_start5",1.0,true},
 {"stp1_start6","stp1_start6",1.0,true},
 {"stp1_start7","stp1_start7",1.0,true},
 {"stp1_start8","stp1_start8",1.0,true},
 {"stp1_start9","stp1_start9",1.0,true},
 {"stp1_start10","stp1_start10",1.0,true},
 {"stp1_start11","stp1_start11",1.0,true},
 {"stp1_start12","stp1_start12",1.0,true},
 {"stp1_start13","stp1_start13",1.0,true},
 {"stp1_start14","stp1_start14",1.0,true},
 {"stp1_start15","stp1_start15",1.0,true},
 {"stp1_start16","stp1_start16",1.0,true},
 {"stp1_end1","stp1_end1",0.0,true},
 {"stp1_end2","stp1_end2",0.0,true},
 {"stp1_end3","stp1_end3",0.0,true},
 {"stp1_end4","stp1_end4",0.0,true},
 {"stp1_end5","stp1_end5",0.0,true},
 {"stp1_end6","stp1_end6",0.0,true},
 {"stp1_end7","stp1_end7",0.0,true},
 {"stp1_end8","stp1_end8",0.0,true},
 {"stp1_end9","stp1_end9",0.0,true},
 {"stp1_end10","stp1_end10",0.0,true},
 {"stp1_end11","stp1_end11",0.0,true},
 {"stp1_end12","stp1_end12",0.0,true},
 {"stp1_end13","stp1_end13",0.0,true},
 {"stp1_end14","stp1_end14",0.0,true},
 {"stp1_end15","stp1_end15",0.0,true},
 {"stp1_end16","stp1_end16",0.0,true},
 {"stp1_crvX1","stp1_crvX1",0.5,false},
 {"stp1_crvX2","stp1_crvX2",0.5,false},
 {"stp1_crvX3","stp1_crvX3",0.5,false},
 {"stp1_crvX4","stp1_crvX4",0.5,false},
 {"stp1_crvX5","stp1_crvX5",0.5,false},
 {"stp1_crvX6","stp1_crvX6",0.5,false},
 {"stp1_crvX7","stp1_crvX7",0.5,false},
 {"stp1_crvX8","stp1_crvX8",0.5,false},
 {"stp1_crvX9","stp1_crvX9",0.5,false},
 {"stp1_crvX10","stp1_crvX10",0.5,false},
 {"stp1_crvX11","stp1_crvX11",0.5,false},
 {"stp1_crvX12","stp1_crvX12",0.5,false},
 {"stp1_crvX13","stp1_crvX13",0.5,false},
 {"stp1_crvX14","stp1_crvX14",0.5,false},
 {"stp1_crvX15","stp1_crvX15",0.5,false},
 {"stp1_crvX16","stp1_crvX16",0.5,false},
 {"stp1_crvY1","stp1_crvY1",0.5,false},
 {"stp1_crvY2","stp1_crvY2",0.5,false},
 {"stp1_crvY3","stp1_crvY3",0.5,false},
 {"stp1_crvY4","stp1_crvY4",0.5,false},
 {"stp1_crvY5","stp1_crvY5",0.5,false},
 {"stp1_crvY6","stp1_crvY6",0.5,false},
 {"stp1_crvY7","stp1_crvY7",0.5,false},
 {"stp1_crvY8","stp1_crvY8",0.5,false},
 {"stp1_crvY9","stp1_crvY9",0.5,false},
 {"stp1_crvY10","stp1_crvY10",0.5,false},
 {"stp1_crvY11","stp1_crvY11",0.5,false},
 {"stp1_crvY12","stp1_crvY12",0.5,false},
 {"stp1_crvY13","stp1_crvY13",0.5,false},
 {"stp1_crvY14","stp1_crvY14",0.5,false},
 {"stp1_crvY15","stp1_crvY15",0.5,false},
 {"stp1_crvY16","stp1_crvY16",0.5,false},
 {"stp1_repeat1","stp1_rep1",0.0,true},
 {"stp1_repeat2","stp1_rep2",0.0,true},
 {"stp1_repeat3","stp1_rep3",0.0,true},
 {"stp1_repeat4","stp1_rep4",0.0,true},
 {"stp1_repeat5","stp1_rep5",0.0,true},
 {"stp1_repeat6","stp1_rep6",0.0,true},
 {"stp1_repeat7","stp1_rep7",0.0,true},
 {"stp1_repeat8","stp1_rep8",0.0,true},
 {"stp1_repeat9","stp1_rep9",0.0,true},
 {"stp1_repeat10","stp1_rep10",0.0,true},
 {"stp1_repeat11","stp1_rep11",0.0,true},
 {"stp1_repeat12","stp1_rep12",0.0,true},
 {"stp1_repeat13","stp1_rep13",0.0,true},
 {"stp1_repeat14","stp1_rep14",0.0,true},
 {"stp1_repeat15","stp1_rep15",0.0,true},
 {"stp1_repeat16","stp1_rep16",0.0,true},
 {"stp1_rate","stp1_rate",0.5,false},
 {"stp1_time","stp1_time",0.013013,false},
 {"stp1_mode","stp1_mode",0.002002,false},
 {"stp1_start","stp1_start",0.0,true},
 {"stp1_stop","stp1_stop",0.015015,false},
 {"stp1_mono","stp1_mono",0.0,true},
 {"stp1_rtrg","stp1_rtrg",1.0,true},
 {"stp1_loop","stp1_loop",1.0,true},
 {"stp1_hold1","stp1_hold1",0.0,true},
 {"stp1_hold2","stp1_hold2",0.0,true},
 {"stp1_hold3","stp1_hold3",0.0,true},
 {"stp1_hold4","stp1_hold4",0.0,true},
 {"stp1_hold5","stp1_hold5",0.0,true},
 {"stp1_hold6","stp1_hold6",0.0,true},
 {"stp1_hold7","stp1_hold7",0.0,true},
 {"stp1_hold8","stp1_hold8",0.0,true},
 {"stp1_hold9","stp1_hold9",0.0,true},
 {"stp1_hold10","stp1_hold10",0.0,true},
 {"stp1_hold11","stp1_hold11",0.0,true},
 {"stp1_hold12","stp1_hold12",0.0,true},
 {"stp1_hold13","stp1_hold13",0.0,true},
 {"stp1_hold14","stp1_hold14",0.0,true},
 {"stp1_hold15","stp1_hold15",0.0,true},
 {"stp1_hold16","stp1_hold16",0.0,true},
 {"stp2_start1","stp2_start1",1.0,true},
 {"stp2_start2","stp2_start2",1.0,true},
 {"stp2_start3","stp2_start3",1.0,true},
 {"stp2_start4","stp2_start4",1.0,true},
 {"stp2_start5","stp2_start5",1.0,true},
 {"stp2_start6","stp2_start6",1.0,true},
 {"stp2_start7","stp2_start7",1.0,true},
 {"stp2_start8","stp2_start8",1.0,true},
 {"stp2_start9","stp2_start9",1.0,true},
 {"stp2_start10","stp2_start10",1.0,true},
 {"stp2_start11","stp2_start11",1.0,true},
 {"stp2_start12","stp2_start12",1.0,true},
 {"stp2_start13","stp2_start13",1.0,true},
 {"stp2_start14","stp2_start14",1.0,true},
 {"stp2_start15","stp2_start15",1.0,true},
 {"stp2_start16","stp2_start16",1.0,true},
 {"stp2_end1","stp2_end1",0.0,true},
 {"stp2_end2","stp2_end2",0.0,true},
 {"stp2_end3","stp2_end3",0.0,true},
 {"stp2_end4","stp2_end4",0.0,true},
 {"stp2_end5","stp2_end5",0.0,true},
 {"stp2_end6","stp2_end6",0.0,true},
 {"stp2_end7","stp2_end7",0.0,true},
 {"stp2_end8","stp2_end8",0.0,true},
 {"stp2_end9","stp2_end9",0.0,true},
 {"stp2_end10","stp2_end10",0.0,true},
 {"stp2_end11","stp2_end11",0.0,true},
 {"stp2_end12","stp2_end12",0.0,true},
 {"stp2_end13","stp2_end13",0.0,true},
 {"stp2_end14","stp2_end14",0.0,true},
 {"stp2_end15","stp2_end15",0.0,true},
 {"stp2_end16","stp2_end16",0.0,true},
 {"stp2_crvX1","stp2_crvX1",0.5,false},
 {"stp2_crvX2","stp2_crvX2",0.5,false},
 {"stp2_crvX3","stp2_crvX3",0.5,false},
 {"stp2_crvX4","stp2_crvX4",0.5,false},
 {"stp2_crvX5","stp2_crvX5",0.5,false},
 {"stp2_crvX6","stp2_crvX6",0.5,false},
 {"stp2_crvX7","stp2_crvX7",0.5,false},
 {"stp2_crvX8","stp2_crvX8",0.5,false},
 {"stp2_crvX9","stp2_crvX9",0.5,false},
 {"stp2_crvX10","stp2_crvX10",0.5,false},
 {"stp2_crvX11","stp2_crvX11",0.5,false},
 {"stp2_crvX12","stp2_crvX12",0.5,false},
 {"stp2_crvX13","stp2_crvX13",0.5,false},
 {"stp2_crvX14","stp2_crvX14",0.5,false},
 {"stp2_crvX15","stp2_crvX15",0.5,false},
 {"stp2_crvX16","stp2_crvX16",0.5,false},
 {"stp2_crvY1","stp2_crvY1",0.5,false},
 {"stp2_crvY2","stp2_crvY2",0.5,false},
 {"stp2_crvY3","stp2_crvY3",0.5,false},
 {"stp2_crvY4","stp2_crvY4",0.5,false},
 {"stp2_crvY5","stp2_crvY5",0.5,false},
 {"stp2_crvY6","stp2_crvY6",0.5,false},
 {"stp2_crvY7","stp2_crvY7",0.5,false},
 {"stp2_crvY8","stp2_crvY8",0.5,false},
 {"stp2_crvY9","stp2_crvY9",0.5,false},
 {"stp2_crvY10","stp2_crvY10",0.5,false},
 {"stp2_crvY11","stp2_crvY11",0.5,false},
 {"stp2_crvY12","stp2_crvY12",0.5,false},
 {"stp2_crvY13","stp2_crvY13",0.5,false},
 {"stp2_crvY14","stp2_crvY14",0.5,false},
 {"stp2_crvY15","stp2_crvY15",0.5,false},
 {"stp2_crvY16","stp2_crvY16",0.5,false},
 {"stp2_repeat1","stp2_rep1",0.0,true},
 {"stp2_repeat2","stp2_rep2",0.0,true},
 {"stp2_repeat3","stp2_rep3",0.0,true},
 {"stp2_repeat4","stp2_rep4",0.0,true},
 {"stp2_repeat5","stp2_rep5",0.0,true},
 {"stp2_repeat6","stp2_rep6",0.0,true},
 {"stp2_repeat7","stp2_rep7",0.0,true},
 {"stp2_repeat8","stp2_rep8",0.0,true},
 {"stp2_repeat9","stp2_rep9",0.0,true},
 {"stp2_repeat10","stp2_rep10",0.0,true},
 {"stp2_repeat11","stp2_rep11",0.0,true},
 {"stp2_repeat12","stp2_rep12",0.0,true},
 {"stp2_repeat13","stp2_rep13",0.0,true},
 {"stp2_repeat14","stp2_rep14",0.0,true},
 {"stp2_repeat15","stp2_rep15",0.0,true},
 {"stp2_repeat16","stp2_rep16",0.0,true},
 {"stp2_rate","stp2_rate",0.5,false},
 {"stp2_time","stp2_time",0.013013,false},
 {"stp2_mode","stp2_mode",0.002002,false},
 {"stp2_start","stp2_start",0.0,true},
 {"stp2_stop","stp2_stop",0.015015,false},
 {"stp2_mono","stp2_mono",0.0,true},
 {"stp2_rtrg","stp2_rtrg",1.0,true},
 {"stp2_loop","stp2_loop",1.0,true},
 {"stp2_hold1","stp2_hold1",0.0,true},
 {"stp2_hold2","stp2_hold2",0.0,true},
 {"stp2_hold3","stp2_hold3",0.0,true},
 {"stp2_hold4","stp2_hold4",0.0,true},
 {"stp2_hold5","stp2_hold5",0.0,true},
 {"stp2_hold6","stp2_hold6",0.0,true},
 {"stp2_hold7","stp2_hold7",0.0,true},
 {"stp2_hold8","stp2_hold8",0.0,true},
 {"stp2_hold9","stp2_hold9",0.0,true},
 {"stp2_hold10","stp2_hold10",0.0,true},
 {"stp2_hold11","stp2_hold11",0.0,true},
 {"stp2_hold12","stp2_hold12",0.0,true},
 {"stp2_hold13","stp2_hold13",0.0,true},
 {"stp2_hold14","stp2_hold14",0.0,true},
 {"stp2_hold15","stp2_hold15",0.0,true},
 {"stp2_hold16","stp2_hold16",0.0,true},
 {"arp_on","arp_on",0.0,true},
 {"arp_length","arp_length",0.5,false},
 {"arp_speed","arp_speed",0.016016,false},
 {"arp_swing","arp_swing",0.5,false},
 {"arp_mode","arp_mode",0.0,true},
 {"arp_octave","arp_octave",0.0,true},
 {"arp_velocity","arp_velocity",0.0,true},
 {"arp_wrap","arp_wrap",0.016016,false},
 {"arp_vel1","arp_vel1",0.78,false},
 {"arp_vel2","arp_vel2",0.78,false},
 {"arp_vel3","arp_vel3",0.78,false},
 {"arp_vel4","arp_vel4",0.78,false},
 {"arp_vel5","arp_vel5",0.78,false},
 {"arp_vel6","arp_vel6",0.78,false},
 {"arp_vel7","arp_vel7",0.78,false},
 {"arp_vel8","arp_vel8",0.78,false},
 {"arp_vel9","arp_vel9",0.78,false},
 {"arp_vel10","arp_vel10",0.78,false},
 {"arp_vel11","arp_vel11",0.78,false},
 {"arp_vel12","arp_vel12",0.78,false},
 {"arp_vel13","arp_vel13",0.78,false},
 {"arp_vel14","arp_vel14",0.78,false},
 {"arp_vel15","arp_vel15",0.78,false},
 {"arp_vel16","arp_vel16",0.78,false},
 {"arp_hold1","arp_hold1",0.0,true},
 {"arp_hold2","arp_hold2",0.0,true},
 {"arp_hold3","arp_hold3",0.0,true},
 {"arp_hold4","arp_hold4",0.0,true},
 {"arp_hold5","arp_hold5",0.0,true},
 {"arp_hold6","arp_hold6",0.0,true},
 {"arp_hold7","arp_hold7",0.0,true},
 {"arp_hold8","arp_hold8",0.0,true},
 {"arp_hold9","arp_hold9",0.0,true},
 {"arp_hold10","arp_hold10",0.0,true},
 {"arp_hold11","arp_hold11",0.0,true},
 {"arp_hold12","arp_hold12",0.0,true},
 {"arp_hold13","arp_hold13",0.0,true},
 {"arp_hold14","arp_hold14",0.0,true},
 {"arp_hold15","arp_hold15",0.0,true},
 {"arp_hold16","arp_hold16",0.0,true},
 {"arp_note1","arp_note1",0.5,false},
 {"arp_note2","arp_note2",0.5,false},
 {"arp_note3","arp_note3",0.5,false},
 {"arp_note4","arp_note4",0.5,false},
 {"arp_note5","arp_note5",0.5,false},
 {"arp_note6","arp_note6",0.5,false},
 {"arp_note7","arp_note7",0.5,false},
 {"arp_note8","arp_note8",0.5,false},
 {"arp_note9","arp_note9",0.5,false},
 {"arp_note10","arp_note10",0.5,false},
 {"arp_note11","arp_note11",0.5,false},
 {"arp_note12","arp_note12",0.5,false},
 {"arp_note13","arp_note13",0.5,false},
 {"arp_note14","arp_note14",0.5,false},
 {"arp_note15","arp_note15",0.5,false},
 {"arp_note16","arp_note16",0.5,false},
 {"shp_mute","shp_mute",0.0,true},
 {"phs_mute","phs_mute",0.0,true},
 {"chr_mute","chr_mute",0.0,true},
 {"del_mute","del_mute",0.0,true},
 {"rev_mute","rev_mute",0.0,true},
 {"warm","warm",1.0,true},
 {"boost","boost",1.0,true},
 {"soft","soft",0.0,true},
 {"macro1","macro1",0.0,true},
 {"macro2","macro2",0.0,true},
 {"macro3","macro3",0.0,true},
 {"macro4","macro4",0.0,true},
 {"pitch_shift","pitch_shift",0.5,false},
 {"pitch_fine","pitch_fine",0.5,false},
 {"bend_wheel","bend_wheel",0.5,false},
 {"mod_wheel","mod_wheel",0.0,true},
 {"anticlick","anticlick",1.0,true},
 {"osc_all_pt","osc_all_pt",0.0,true},
 {"lfo_all_rt","lfo_all_rt",0.0,true},
};
inline constexpr int modulation_source_count=33;
inline constexpr const char*modulation_sources[modulation_source_count]={"off","Osc1","Osc2","Osc3","Osc4","Env1","Env2","Env3","Env4","LFO1","LFO2","LFO3","LFO4","Velocity","KeyFollow","Random_Bipolar","PitchWheel","ModWheel","Aftertouch","FootPedal","Breath","Expression","Sustain","Stepper1","Stepper2","ArpStep","Mod1","Mod2","Mod3","Mod4","Random_Unipolar","Constant_10%","Constant_50%"};
inline constexpr int modulation_target_count=230;
inline constexpr const char*modulation_targets[modulation_target_count]={"","mix_osc1","mix_osc2","mix_osc3","mix_osc4","osc1_note","osc1_ctrlA","osc1_ctrlB","osc1_phase","osc1_wtmix","osc1_udet","osc1_uden","osc1_uwid","osc1_pan","osc1_mixto","osc2_note","osc2_ctrlA","osc2_ctrlB","osc2_phase","osc2_wtmix","osc2_udet","osc2_uden","osc2_uwid","osc2_pan","osc2_mixto","osc3_note","osc3_ctrlA","osc3_ctrlB","osc3_phase","osc3_wtmix","osc3_udet","osc3_uden","osc3_uwid","osc3_pan","osc3_mixto","osc4_note","osc4_ctrlA","osc4_ctrlB","osc4_phase","osc4_wtmix","osc4_udet","osc4_uden","osc4_uwid","osc4_pan","osc4_mixto","flt1_cut","flt1_res","flt2_cut","flt2_res","flt_balance","env1_att","env1_dec","env1_sus","env1_slt","env1_sll","env1_rel","","","env2_att","env2_dec","env2_sus","env2_slt","env2_sll","env2_rel","","","env3_att","env3_dec","env3_sus","env3_slt","env3_sll","env3_rel","","","env4_att","env4_dec","env4_sus","env4_slt","env4_sll","env4_rel","","","lfo1_rate","lfo1_sym","lfo1_phase","lfo1_morph","lfo1_amp","","","lfo2_rate","lfo2_sym","lfo2_phase","lfo2_morph","lfo2_amp","","","lfo3_rate","lfo3_sym","lfo3_phase","lfo3_morph","lfo3_amp","","","lfo4_rate","lfo4_sym","lfo4_phase","lfo4_morph","lfo4_amp","","","shp_drive","shp_bit","shp_sr","shp_hicut","shp_lowcut","shp_wet","phs_freq","phs_fback","phs_spread","phs_rate","phs_depth","phs_wet","chr_delay","chr_fback","chr_rate","chr_depth","chr_wide","chr_hicut","chr_lowcut","chr_wet","del_timeL","del_timeR","del_fback","del_color","del_wide","del_modulate","del_rate","del_wet","rev_pretime","rev_decay","rev_damp","rev_color","rev_wide","rev_wet","x-comp","volume","eq_low_frq","eq_low_Q","eq_low_lev","eq_mid_frq","eq_mid_Q","eq_mid_lev","eq_hi_frq","eq_hi_Q","eq_hi_lev","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","","arp_length","arp_swing","macro1","macro2","macro3","macro4","glide","stp1_rate","stp2_rate","osc1_wave","osc2_wave","osc3_wave","osc4_wave","osc_all_pt","lfo_all_rt"}; // target id -> controlled public parameter
struct Alias {const char*native;const char*canonical;};
inline constexpr Alias aliases[]={{"stp1_rep1","stp1_repeat1"},{"stp1_rep2","stp1_repeat2"},{"stp1_rep3","stp1_repeat3"},{"stp1_rep4","stp1_repeat4"},{"stp1_rep5","stp1_repeat5"},{"stp1_rep6","stp1_repeat6"},{"stp1_rep7","stp1_repeat7"},{"stp1_rep8","stp1_repeat8"},{"stp1_rep9","stp1_repeat9"},{"stp1_rep10","stp1_repeat10"},{"stp1_rep11","stp1_repeat11"},{"stp1_rep12","stp1_repeat12"},{"stp1_rep13","stp1_repeat13"},{"stp1_rep14","stp1_repeat14"},{"stp1_rep15","stp1_repeat15"},{"stp1_rep16","stp1_repeat16"},{"stp2_rep1","stp2_repeat1"},{"stp2_rep2","stp2_repeat2"},{"stp2_rep3","stp2_repeat3"},{"stp2_rep4","stp2_repeat4"},{"stp2_rep5","stp2_repeat5"},{"stp2_rep6","stp2_repeat6"},{"stp2_rep7","stp2_repeat7"},{"stp2_rep8","stp2_repeat8"},{"stp2_rep9","stp2_repeat9"},{"stp2_rep10","stp2_repeat10"},{"stp2_rep11","stp2_repeat11"},{"stp2_rep12","stp2_repeat12"},{"stp2_rep13","stp2_repeat13"},{"stp2_rep14","stp2_repeat14"},{"stp2_rep15","stp2_repeat15"},{"stp2_rep16","stp2_repeat16"}};
inline constexpr const char native_state_template[]="{\"preset\":{\"params\":[],\"current\":0},\"selected_bank\":\"\",\"gui_scale\":1,\"perf_panel_show\":1,\"theme_id\":0,\"version\":\"1.5.10-5183\",\"scala\":\"{\\r\\n  \\\"microtuning\\\": [\\r\\n  ],\\r\\n  \\\"selected_file\\\": \\\"\\\",\\r\\n  \\\"ref_note\\\": 69,\\r\\n  \\\"a4_freq\\\": 4\\r\\n}\\r\\n\",\"uuid\":\"\",\"preset_path_obj\":{},\"factory_expanded\":-1,\"preset_meta\":{\"name\":\"init\",\"author\":\"\",\"vendor\":\"\",\"bank\":\"\",\"notes\":\"\",\"icon\":\"\"},\"preset_manager\":{\"filter\":\"\",\"fav_only\":false,\"sel_folder\":{\"id\":-1,\"label\":\"\",\"index\":0},\"from_history\":false,\"show_history\":false,\"sel_preset\":{\"index\":-1,\"id\":-1,\"type\":0,\"name\":\"\",\"dir_id\":-1},\"metadata\":[]}}";
}}



// ---- native_parameter_normalization.h ----

#include <cmath>
#include <cstdint>
#include <limits>
namespace spirebridge {
// Spire1.5.10 public/file parameter normalization, not UI display scaling.
// Scalar descriptor metadata measured off RT; runtime never loads Native.
// Descriptor JSON SHA256: 4e0fd47293abe954eb7fd400cf25a2b949c2473eb1e54a920969a79bf22ebc45
struct NativeParameterDescriptor {uint16_t choiceCount,scaleCount;};
inline constexpr NativeParameterDescriptor nativeParameterDescriptors[725]={
 {6,1000},{16,1000},{37,1000},{37,1000},{2,0},{0,0},{2,0},{0,0},{0,0},{0,0},{3,0},{2,0},
 {0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},
 {0,0},{7,1000},{9,0},{23,0},{0,0},{0,0},{0,0},{0,0},{49,1000},{0,0},{0,0},{0,0},
 {9,1000},{18,1000},{0,0},{0,0},{2,0},{2,0},{2,0},{0,0},{7,1000},{9,0},{23,0},{0,0},
 {0,0},{0,0},{0,0},{49,1000},{0,0},{0,0},{0,0},{9,1000},{18,1000},{0,0},{0,0},{2,0},
 {2,0},{2,0},{0,0},{7,1000},{9,0},{23,0},{0,0},{0,0},{0,0},{0,0},{49,1000},{0,0},
 {0,0},{0,0},{9,1000},{18,1000},{0,0},{0,0},{2,0},{2,0},{2,0},{0,0},{7,1000},{9,0},
 {23,0},{0,0},{0,0},{0,0},{0,0},{49,1000},{0,0},{0,0},{0,0},{9,1000},{18,1000},{0,0},
 {0,0},{2,0},{2,0},{2,0},{0,0},{7,1000},{6,1000},{0,0},{0,0},{7,1000},{6,1000},{0,0},
 {0,0},{2,0},{2,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{3,0},
 {3,0},{3,0},{3,0},{230,1000},{0,0},{0,0},{230,1000},{0,0},{0,0},{0,0},{0,0},{0,0},
 {0,0},{0,0},{0,0},{3,0},{3,0},{3,0},{3,0},{230,1000},{0,0},{0,0},{230,1000},{0,0},
 {0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{3,0},{3,0},{3,0},{3,0},{230,1000},
 {0,0},{0,0},{230,1000},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{3,0},
 {3,0},{3,0},{3,0},{230,1000},{0,0},{0,0},{230,1000},{0,0},{0,0},{0,0},{21,1000},{0,0},
 {2,0},{2,0},{0,0},{0,0},{52,1000},{0,0},{0,0},{230,1000},{0,0},{0,0},{230,1000},{0,0},
 {0,0},{0,0},{21,1000},{0,0},{2,0},{2,0},{0,0},{0,0},{52,1000},{0,0},{0,0},{230,1000},
 {0,0},{0,0},{230,1000},{0,0},{0,0},{0,0},{21,1000},{0,0},{2,0},{2,0},{0,0},{0,0},
 {52,1000},{0,0},{0,0},{230,1000},{0,0},{0,0},{230,1000},{0,0},{0,0},{0,0},{21,1000},{0,0},
 {2,0},{2,0},{0,0},{0,0},{52,1000},{0,0},{0,0},{230,1000},{0,0},{0,0},{230,1000},{0,0},
 {0,0},{12,1000},{2,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{2,0},{9,1000},{0,0},
 {0,0},{0,0},{0,0},{0,0},{0,0},{2,0},{0,0},{7,1000},{0,0},{0,0},{0,0},{0,0},
 {0,0},{0,0},{0,0},{0,0},{0,0},{21,1000},{21,1000},{2,0},{2,0},{0,0},{0,0},{0,0},
 {0,0},{0,0},{0,0},{5,1000},{2,0},{0,0},{21,1000},{0,0},{0,0},{0,0},{0,0},{0,0},
 {33,1000},{33,1000},{0,0},{230,1000},{0,0},{230,1000},{0,0},{230,1000},{0,0},{230,1000},{33,1000},{33,1000},
 {0,0},{230,1000},{0,0},{230,1000},{0,0},{230,1000},{0,0},{230,1000},{33,1000},{33,1000},{0,0},{230,1000},
 {0,0},{230,1000},{0,0},{230,1000},{0,0},{230,1000},{33,1000},{33,1000},{0,0},{230,1000},{0,0},{230,1000},
 {0,0},{230,1000},{0,0},{230,1000},{33,1000},{33,1000},{0,0},{230,1000},{0,0},{230,1000},{0,0},{230,1000},
 {0,0},{230,1000},{33,1000},{33,1000},{0,0},{230,1000},{0,0},{230,1000},{0,0},{230,1000},{0,0},{230,1000},
 {33,1000},{33,1000},{0,0},{230,1000},{0,0},{230,1000},{0,0},{230,1000},{0,0},{230,1000},{33,1000},{33,1000},
 {0,0},{230,1000},{0,0},{230,1000},{0,0},{230,1000},{0,0},{230,1000},{33,1000},{33,1000},{0,0},{230,1000},
 {0,0},{230,1000},{0,0},{230,1000},{0,0},{230,1000},{33,1000},{33,1000},{0,0},{230,1000},{0,0},{230,1000},
 {0,0},{230,1000},{0,0},{230,1000},{33,1000},{33,1000},{0,0},{230,1000},{0,0},{230,1000},{0,0},{230,1000},
 {0,0},{230,1000},{33,1000},{33,1000},{0,0},{230,1000},{0,0},{230,1000},{0,0},{230,1000},{0,0},{230,1000},
 {33,1000},{33,1000},{0,0},{230,1000},{0,0},{230,1000},{0,0},{230,1000},{0,0},{230,1000},{33,1000},{33,1000},
 {0,0},{230,1000},{0,0},{230,1000},{0,0},{230,1000},{0,0},{230,1000},{33,1000},{33,1000},{0,0},{230,1000},
 {0,0},{230,1000},{0,0},{230,1000},{0,0},{230,1000},{2,0},{2,0},{2,0},{2,0},{0,0},{0,0},
 {0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},
 {0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},
 {0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},
 {0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},
 {0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},
 {0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},
 {0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{21,1000},{3,1000},{16,1000},{16,1000},{2,0},
 {2,0},{2,0},{2,0},{2,0},{2,0},{2,0},{2,0},{2,0},{2,0},{2,0},{2,0},{2,0},
 {2,0},{2,0},{2,0},{2,0},{2,0},{2,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},
 {0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},
 {0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},
 {0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},
 {0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},
 {0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},
 {0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},
 {0,0},{0,0},{0,0},{21,1000},{3,1000},{16,1000},{16,1000},{2,0},{2,0},{2,0},{2,0},{2,0},
 {2,0},{2,0},{2,0},{2,0},{2,0},{2,0},{2,0},{2,0},{2,0},{2,0},{2,0},{2,0},
 {2,0},{2,0},{2,0},{0,0},{21,1000},{0,0},{10,1000},{4,1000},{5,1000},{17,1000},{0,0},{0,0},
 {0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},
 {0,0},{0,0},{2,0},{2,0},{2,0},{2,0},{2,0},{2,0},{2,0},{2,0},{2,0},{2,0},
 {2,0},{2,0},{2,0},{2,0},{2,0},{2,0},{49,0},{49,0},{49,0},{49,0},{49,0},{49,0},
 {49,0},{49,0},{49,0},{49,0},{49,0},{49,0},{49,0},{49,0},{49,0},{49,0},{2,0},{2,0},
 {2,0},{2,0},{2,0},{2,0},{2,0},{2,0},{0,0},{0,0},{0,0},{0,0},{129,0},{199,0},
 {0,0},{0,0},{0,0},{0,0},{0,0},
};
// Portable x86 CVTTSS2SI result, including NaN/infinity/out-of-int32 range.
inline int32_t nativeTruncateParameter(float value){if(!std::isfinite(value)||value>=2147483648.f||value< -2147483648.f)return std::numeric_limits<int32_t>::min();return int32_t(value);}
inline float normalizeNativeParameter(int id,float value){
 if(id<0||id>=725)return 0;
 const auto&d=nativeParameterDescriptors[id];
 if(!d.choiceCount){if(value>=1.f)return 1.f;if(value>=0.f)return value;return 0.f;}
 float factor=float(d.scaleCount?d.scaleCount:d.choiceCount);factor+=-.01f;
 const int32_t choice=nativeTruncateParameter(factor*value);
 if(choice>=d.choiceCount)return float(d.choiceCount-1)*(1.f/999.f);
 if(choice<0)return 0.f;
 return value;
}
// UI descriptor index is separate from the normalized value sent to DSP.
inline int nativeParameterLatchedIndex(int id,float value){
 if(id<0||id>=725)return 0;const auto&d=nativeParameterDescriptors[id];if(!d.choiceCount)return 0;
 float factor=float(d.scaleCount?d.scaleCount:d.choiceCount);factor+=-.01f;int index=nativeTruncateParameter(factor*value);
 if(index>=d.choiceCount)return d.choiceCount-1;if(index<0)return 0;return index;
}
// The normalized value, not the descriptor's UI index, reaches the DSP.
// Example: Soft input100 reads back1/999 and sounds like Off, despite UI index1.
inline float nativeParameterEngineValue(int id,float value){
 const float normalized=normalizeNativeParameter(id,value);
 if(normalized>=1.f)return 1.f;if(normalized>=0.f)return normalized;return 0.f;
}
}


#include <zlib.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#if defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#endif
namespace spirebridge { namespace formats {
constexpr size_t maxFile=64u*1024u*1024u,maxArchive=1024u*1024u*1024u;
struct Preset {
 std::string name,source,format,bank;int index=-1;
 int declaredCount=0;            // positional schema size (442/711/714/725) or 0 for name-keyed / metadata-only
 std::vector<float> values;      // positional public values (declaredCount entries, or 725 for name-keyed input)
 std::vector<double> exact;      // JSON sources: the stored numbers before f32 rounding (re-export keeps them)
 std::vector<uint8_t> exactInteger; // JSON sources: number written as an integer
 std::vector<bool> present;      // name-keyed input: which public ids were given
 bool nameKeyed=false,metadataOnly=false,emptyPayload=false,incomplete=false;
 // Raw data stays incomplete. Only the canonical two-byte SBF writer defect
 // has an effective playback value from the reader's explicit retained buffer.
 bool sbfTailResolved=false;float sbfTailValue=0;std::string sbfTailOrigin;
 int sbfPerformanceArrays=0;uint8_t sbfPerformanceMask=0;std::array<int8_t,3> sbfPerformance{};
 std::vector<std::string> warnings,unmapped;
 std::vector<std::pair<std::string,double>> rangeViolations;
 bool hasNativeState=false;json::Value nativeState; // preserved for re-export
 json::Value metadata;           // SPF2/native metadata fields (object)
 int completeCount()const{if(nameKeyed){int n=0;for(bool b:present)n+=b;return n;}return int(values.size());}
};
struct Error {std::string source;int index=-1;std::string error;};
struct Library {
 std::vector<Preset> presets;std::vector<Error> errors;
 // Native file loader retains this buffer between SBF reads. Initialize it to
 // zero instead of reproducing Native's undefined initial heap contents.
 std::vector<uint8_t> sbfFileBuffer;std::string previousSbfSource;
};
// ---------- helpers ----------
inline std::string lower(std::string s){for(auto&c:s)c=char(std::tolower((unsigned char)c));return s;}
inline std::string suffix(const std::string&label){size_t slash=label.find_last_of("/!");size_t dot=label.find_last_of('.');if(dot==std::string::npos||(slash!=std::string::npos&&dot<slash))return "";return lower(label.substr(dot));}
inline std::string stem(const std::string&label){size_t slash=label.find_last_of("/!");std::string n=slash==std::string::npos?label:label.substr(slash+1);size_t dot=n.find_last_of('.');return dot==std::string::npos||dot==0?n:n.substr(0,dot);}
inline std::string baseName(const std::string&path){size_t slash=path.find_last_of('/');return slash==std::string::npos?path:path.substr(slash+1);}
inline bool knownMember(const std::string&s){static const char*e[]={".spf2",".spf",".sbf",".swzip",".fxp",".fxb",".aupreset",".json",".bin",".zip"};for(auto x:e)if(s==x)return true;return false;}
inline uint32_t be32(const uint8_t*p){return uint32_t(p[0])<<24|uint32_t(p[1])<<16|uint32_t(p[2])<<8|p[3];}
inline uint32_t le32(const uint8_t*p){return uint32_t(p[3])<<24|uint32_t(p[2])<<16|uint32_t(p[1])<<8|p[0];}
inline uint16_t le16(const uint8_t*p){return uint16_t(p[1]<<8|p[0]);}
inline float lef(const uint8_t*p){uint32_t u=le32(p);float f;std::memcpy(&f,&u,4);return f;}
inline float bef(const uint8_t*p){uint32_t u=be32(p);float f;std::memcpy(&f,&u,4);return f;}
// Python bytes.decode('utf8','replace'): invalid sequences become U+FFFD per maximal subpart.
inline std::string utf8Replace(const uint8_t*p,size_t n){std::string o;size_t i=0;const char rep[]="\xEF\xBF\xBD";
 while(i<n){uint8_t c=p[i];if(c<0x80){o+=char(c);i++;continue;}int need;uint8_t lo=0x80,hi=0xBF;
  if(c>=0xC2&&c<=0xDF)need=1;else if(c==0xE0){need=2;lo=0xA0;}else if(c==0xED){need=2;hi=0x9F;}else if(c>=0xE1&&c<=0xEF)need=2;else if(c==0xF0){need=3;lo=0x90;}else if(c==0xF4){need=3;hi=0x8F;}else if(c>=0xF1&&c<=0xF3)need=3;else{o+=rep;i++;continue;}
  size_t k=1;bool ok=true;for(;k<=size_t(need);k++){if(i+k>=n){ok=false;break;}uint8_t b=p[i+k];uint8_t l=k==1?lo:0x80,h=k==1?hi:0xBF;if(b<l||b>h){ok=false;break;}}
  if(ok){o.append((const char*)p+i,size_t(need)+1);i+=size_t(need)+1;}else{o+=rep;i+=k;}}
 return o;}
inline std::string pyBytesRepr(const uint8_t*p,size_t n){std::string o="b'";for(size_t i=0;i<n;i++){uint8_t c=p[i];if(c=='\\'||c=='\'')o+='\\',o+=char(c);else if(c=='\t')o+="\\t";else if(c=='\n')o+="\\n";else if(c=='\r')o+="\\r";else if(c>=0x20&&c<0x7f)o+=char(c);else{char b[8];std::snprintf(b,sizeof b,"\\x%02x",c);o+=b;}}return o+"'";}
inline std::string cstrField(const uint8_t*p,size_t n){size_t k=0;while(k<n&&p[k])k++;return utf8Replace(p,k);}
inline bool b64decode(const std::string&in,std::vector<uint8_t>&out,bool strip=true){
 std::string s=in;if(strip){while(!s.empty()&&(s.back()=='\0'||s.back()=='\r'||s.back()=='\n'||s.back()==' '))s.pop_back();}
 if(s.size()%4)return false;out.clear();out.reserve(s.size()/4*3);
 auto val=[](char c)->int{if(c>='A'&&c<='Z')return c-'A';if(c>='a'&&c<='z')return c-'a'+26;if(c>='0'&&c<='9')return c-'0'+52;if(c=='+')return 62;if(c=='/')return 63;return -1;};
 for(size_t i=0;i<s.size();i+=4){int v[4];int pad=0;for(int k=0;k<4;k++){char c=s[i+k];if(c=='='){if(i+4!=s.size()||k<2)return false;v[k]=0;pad++;}else{if(pad)return false;v[k]=val(c);if(v[k]<0)return false;}}
  uint32_t t=uint32_t(v[0])<<18|uint32_t(v[1])<<12|uint32_t(v[2])<<6|uint32_t(v[3]);out.push_back(uint8_t(t>>16));if(pad<2)out.push_back(uint8_t(t>>8));if(pad<1)out.push_back(uint8_t(t));}
 return true;}
inline std::string b64encode(const uint8_t*p,size_t n){static const char*a="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";std::string o;o.reserve((n+2)/3*4);
 for(size_t i=0;i<n;i+=3){uint32_t t=uint32_t(p[i])<<16|(i+1<n?uint32_t(p[i+1])<<8:0)|(i+2<n?p[i+2]:0);o+=a[t>>18&63];o+=a[t>>12&63];o+=i+1<n?a[t>>6&63]:'=';o+=i+2<n?a[t&63]:'=';}return o;}
// Raw DEFLATE (wbits -15); strict like Python: complete stream, no trailing data, size limit.
inline bool inflateRaw(const uint8_t*p,size_t n,std::vector<uint8_t>&out,std::string&err,size_t limit=maxFile){
 z_stream z{};if(inflateInit2(&z,-15)!=Z_OK){err="zlib init";return false;}out.clear();z.next_in=const_cast<Bytef*>(p);z.avail_in=uInt(n);
 uint8_t buf[65536];int r;do{z.next_out=buf;z.avail_out=sizeof buf;r=inflate(&z,Z_NO_FLUSH);if(r!=Z_OK&&r!=Z_STREAM_END){inflateEnd(&z);err=r==Z_BUF_ERROR?"Incomplete/trailing native deflate stream":std::string("Unsupported native state encoding: ")+(z.msg?z.msg:"inflate error");return false;}
  out.insert(out.end(),buf,buf+(sizeof buf-z.avail_out));if(out.size()>limit){inflateEnd(&z);err="Inflated native state exceeds limit";return false;}}while(r!=Z_STREAM_END&&(z.avail_in>0||z.avail_out==0));
 const bool end=r==Z_STREAM_END,trailing=z.avail_in!=0;inflateEnd(&z);if(!end||trailing){err="Incomplete/trailing native deflate stream";return false;}return true;}
inline std::vector<uint8_t> deflateRaw(const std::string&s){z_stream z{};deflateInit2(&z,9,Z_DEFLATED,-15,8,Z_DEFAULT_STRATEGY);std::vector<uint8_t> out(deflateBound(&z,uLong(s.size()))+16);
 z.next_in=(Bytef*)s.data();z.avail_in=uInt(s.size());z.next_out=out.data();z.avail_out=uInt(out.size());deflate(&z,Z_FINISH);out.resize(z.total_out);deflateEnd(&z);return out;}
// ---------- schema mapping ----------
inline int indexOfName(const std::string&key){
 std::string k=key;for(const auto&a:schema::aliases)if(k==a.native){k=a.canonical;break;}
 for(int i=0;i<schema::parameter_count;i++)if(k==schema::parameters[i].name)return i;return -1;}
inline bool positionalCountKnown(size_t n){return n==0||n==442||n==706||n==711||n==714||n==722||n==725;}
inline void noteRange(Preset&p){for(size_t i=0;i<p.values.size();i++)if((!p.nameKeyed||p.present[i])&&!(p.values[i]>=0&&p.values[i]<=1))p.rangeViolations.push_back({schema::parameters[i].name,p.values[i]});}
inline Preset positional(const std::string&name,const std::vector<float>&v,const std::string&source,const std::string&format,int declared){Preset p;p.name=name;p.source=source;p.format=format;p.declaredCount=declared;p.values=v;noteRange(p);return p;}
// Native-state JSON or SPF2 JSON document -> preset (formats.py native_json).
inline bool fromJson(const json::Value&doc,const std::string&source,const std::string&format,const std::string*name,Preset&out,std::string&err){
 if(doc.type!=json::Value::Object){err="Preset JSON must be an object";return false;}
 if(const auto*params=doc.get("parameters");params&&params->type==json::Value::Object){
  Preset p;p.source=source;p.format=format;p.nameKeyed=true;p.values.assign(schema::parameter_count,0.f);p.present.assign(schema::parameter_count,false);p.metadata.type=json::Value::Object;
  for(const auto&f:doc.fields)if(f.first!="parameters")p.metadata.fields.push_back(f);
  for(const auto&f:params->fields){const auto&v=f.second;double x;if(v.type==json::Value::Bool)x=v.b?1:0;else if(v.isNumber())x=v.number();else{err="Non-finite/non-numeric parameter: "+f.first;return false;}
   if(!std::isfinite(x)){err="Non-finite/non-numeric parameter: "+f.first;return false;}
   int id=indexOfName(f.first);if(id<0){p.unmapped.push_back(f.first);continue;}if(p.present[id]){err="Ambiguous duplicate parameter after alias mapping: "+std::string(schema::parameters[id].name);return false;}
   p.values[id]=float(x);p.present[id]=true;if(p.exact.empty()){p.exact.assign(schema::parameter_count,0.0);p.exactInteger.assign(schema::parameter_count,0);}p.exact[id]=x;p.exactInteger[id]=v.type!=json::Value::Float;}
  p.name=name&&!name->empty()?*name:stem(source);noteRange(p);out=std::move(p);return true;} /* formats.py: name or file stem */
 const auto*preset=doc.get("preset");
 if(preset&&preset->type==json::Value::Object){const auto*params=preset->get("params");if(params&&params->type==json::Value::Array){
  const auto*meta=doc.get("preset_meta");if(meta&&meta->type!=json::Value::Object){err="Native preset metadata must be an object";return false;}
  const size_t n=params->items.size();if(!(n==0||n==442||n==711||n==714||n==725)){err="Unsupported positional schema: "+std::to_string(n)+" values; supported observed counts: 442,711,714,725";return false;}
  std::vector<float> v(n);std::vector<double> ex(n);std::vector<uint8_t> exi(n);for(size_t i=0;i<n;i++){const auto&x=params->items[i];double d;if(x.type==json::Value::Bool)d=x.b;else if(x.isNumber())d=x.number();else{err="Non-finite/non-numeric parameter: "+std::string(schema::parameters[i].name);return false;}if(!std::isfinite(d)){err="Non-finite/non-numeric parameter: "+std::string(schema::parameters[i].name);return false;}v[i]=float(d);ex[i]=d;exi[i]=x.type!=json::Value::Float;}
  std::string nm=name?*name:"";if(nm.empty()){const json::Value*mn=meta?meta->get("name"):nullptr;nm=mn&&mn->type==json::Value::String&&!mn->s.empty()?mn->s:stem(source);}
  out=positional(nm,v,source,format,int(n));out.exact=ex;out.exactInteger=exi;if(meta)out.metadata=*meta;else out.metadata.type=json::Value::Object;out.hasNativeState=true;out.nativeState=doc;return true;}}
 if(doc.get("ir_version")){err="SpireBridge IR JSON is a Python-tool interchange file, not a Spire preset";return false;}
 static const char*metaKeys[]={"name","author","vendor","bank","notes","icon","favorite","tags","version"};
 bool onlyMeta=!doc.fields.empty(),anyName=false;for(const auto&f:doc.fields){bool ok=false;for(auto k:metaKeys)if(f.first==k)ok=true;onlyMeta=onlyMeta&&ok;anyName=anyName||f.first=="name"||f.first=="bank"||f.first=="author";}
 if(onlyMeta&&anyName){Preset p;p.source=source;p.format=format;p.metadataOnly=true;p.metadata=doc;const json::Value*n=doc.get("name");const json::Value*b=doc.get("bank");
  p.name=name&&!name->empty()?*name:(n&&n->type==json::Value::String&&!n->s.empty()?n->s:(b&&b->type==json::Value::String&&!b->s.empty()?b->s:stem(source)));p.warnings.push_back("Metadata only: no serialized sound parameters");out=std::move(p);return true;}
 err="JSON is not a recognized Spire preset/state/IR";return false;}
// SpireBridge IR (Python-tool interchange): same refusals as formats.py for malformed IR; a valid IR is not a Spire file.
inline std::string irRefusal(const json::Value&doc,const json::Value&ir){if(!(ir.type==json::Value::Integer&&ir.i==1))return "Unsupported canonical IR version";
 const json::Value*p=doc.get("parameters"),*s=doc.get("source");if(!p||p->type!=json::Value::Object||!s||s->type!=json::Value::Object)return "Invalid canonical IR structure";
 return "SpireBridge IR JSON is a Python-tool interchange file, not a Spire preset";}
inline bool inflateChunk(const uint8_t*p,size_t n,json::Value&doc,std::string&err){
 std::vector<uint8_t> bin,raw;if(!b64decode(std::string((const char*)p,n),bin)){err="Unsupported native state encoding: invalid base64";return false;}
 if(!inflateRaw(bin.data(),bin.size(),raw,err))return false;json::Parser parser;if(!parser.parse((const char*)raw.data(),raw.size(),doc)){err="Unsupported native state encoding: "+parser.error();return false;}return true;}
// ---------- ZIP ----------
struct ZipMember {std::string name;uint32_t method=0,compressed=0,size=0,localOffset=0;bool dir=false;};
inline bool isZip(const std::vector<uint8_t>&r){return r.size()>=22&&r[0]=='P'&&r[1]=='K'&&(r[2]==3||r[2]==5)&&(r[3]==4||r[3]==6);}
inline bool zipMembers(const std::vector<uint8_t>&r,std::vector<ZipMember>&m,std::string&err){
 if(r.size()<22){err="Truncated ZIP";return false;}size_t eocd=std::string::npos;for(size_t i=r.size()-22;;i--){if(r[i]=='P'&&r[i+1]=='K'&&r[i+2]==5&&r[i+3]==6){eocd=i;break;}if(i==0||r.size()-i>65557)break;}
 if(eocd==std::string::npos){err="ZIP end record not found";return false;}const uint16_t entries=le16(&r[eocd+10]);const uint32_t cdOff=le32(&r[eocd+16]);
 if(entries==0xFFFF||cdOff==0xFFFFFFFFu){err="ZIP64 archives are not supported";return false;}size_t p=cdOff;
 for(int e=0;e<entries;e++){if(p+46>r.size()||le32(&r[p])!=0x02014b50){err="Corrupt ZIP central directory";return false;}
  ZipMember z;z.method=le16(&r[p+10]);z.compressed=le32(&r[p+20]);z.size=le32(&r[p+24]);const uint16_t nl=le16(&r[p+28]),xl=le16(&r[p+30]),cl=le16(&r[p+32]);z.localOffset=le32(&r[p+42]);
  if(p+46+nl>r.size()){err="Corrupt ZIP central directory";return false;}z.name.assign((const char*)&r[p+46],nl);z.dir=!z.name.empty()&&z.name.back()=='/';m.push_back(z);p+=46+nl+xl+cl;}
 return true;}
inline bool zipRead(const std::vector<uint8_t>&r,const ZipMember&z,std::vector<uint8_t>&out,std::string&err){
 size_t p=z.localOffset;if(p+30>r.size()||le32(&r[p])!=0x04034b50){err="Corrupt ZIP local header";return false;}size_t data=p+30+le16(&r[p+26])+le16(&r[p+28]);if(data+z.compressed>r.size()){err="Truncated ZIP member";return false;}
 if(z.method==0){out.assign(r.begin()+long(data),r.begin()+long(data+z.compressed));}
 else if(z.method==8){if(!inflateRaw(&r[data],z.compressed,out,err,maxFile+1))return false;}
 else{err="Unsupported ZIP compression method "+std::to_string(z.method);return false;}
 if(out.size()!=z.size){err="ZIP member size mismatch";return false;}const uLong crc=crc32(0,out.data(),uInt(out.size()));(void)crc;return true;}
// ---------- plist (vstdata) ----------
inline bool xmlPlistVstdata(const std::vector<uint8_t>&raw,std::vector<uint8_t>&out,std::string&err){
 std::string s((const char*)raw.data(),raw.size());size_t k=s.find("<key>vstdata</key>");if(k==std::string::npos){err="AU preset has no recognized Spire vstdata";return false;}
 size_t a=s.find("<data>",k),b=a==std::string::npos?a:s.find("</data>",a);if(a==std::string::npos||b==std::string::npos){err="AU preset has no recognized Spire vstdata";return false;}
 std::string body;for(size_t i=a+6;i<b;i++){char c=s[i];if(c!=' '&&c!='\n'&&c!='\r'&&c!='\t')body+=c;}if(!b64decode(body,out,false)){err="Malformed property list";return false;}return true;}
inline bool binaryPlistVstdata(const std::vector<uint8_t>&raw,std::vector<uint8_t>&out,std::string&err){
#if defined(__APPLE__)
 CFDataRef data=CFDataCreate(nullptr,raw.data(),CFIndex(raw.size()));CFPropertyListRef pl=CFPropertyListCreateWithData(nullptr,data,kCFPropertyListImmutable,nullptr,nullptr);CFRelease(data);
 if(!pl||CFGetTypeID(pl)!=CFDictionaryGetTypeID()){if(pl)CFRelease(pl);err="Malformed property list";return false;}
 const void*v=CFDictionaryGetValue((CFDictionaryRef)pl,CFSTR("vstdata"));if(!v||CFGetTypeID(v)!=CFDataGetTypeID()){CFRelease(pl);err="AU preset has no recognized Spire vstdata";return false;}
 const CFDataRef d=(CFDataRef)v;out.assign(CFDataGetBytePtr(d),CFDataGetBytePtr(d)+CFDataGetLength(d));CFRelease(pl);return true;
#else
 (void)raw;(void)out;err="Binary property lists are supported only on Apple platforms in this build";return false;
#endif
}
// ---------- decode ----------
inline void decode(const std::vector<uint8_t>&raw,const std::string&label,Library&lib,int depth=0);
inline void decodeOrError(const std::vector<uint8_t>&raw,const std::string&label,Library&lib,int depth){decode(raw,label,lib,depth);}
inline bool decodeOne(const std::vector<uint8_t>&raw,const std::string&label,Library&lib,int depth,std::string&err){
 const std::string ext=suffix(label);
 if(raw.empty()&&(ext==".spf"||ext==".spf2"||ext==".sbf"||ext==".swzip")){Preset p;p.name=stem(label);p.source=label;p.format="empty-file";p.emptyPayload=true;lib.presets.push_back(p);return true;}
 if(isZip(raw)){std::vector<ZipMember> members;if(!zipMembers(raw,members,err))return false;std::vector<ZipMember> keep;uint64_t total=0;
  for(auto&m:members){if(m.dir||m.name.rfind("__MACOSX/",0)==0||baseName(m.name).rfind('.',0)==0)continue;keep.push_back(m);total+=m.size;}
  if(total>maxArchive){err="Archive expansion size limit exceeded";return false;}
  const size_t before=lib.presets.size(),errorsBefore=lib.errors.size();
  for(auto&m:keep){if(!knownMember(suffix(m.name)))continue;const std::string inner=label+"!"+m.name;std::vector<uint8_t> data;std::string e;
   if(!zipRead(raw,m,data,e)){lib.errors.push_back({inner,-1,e});continue;}decode(data,inner,lib,depth+1);}
  if(lib.presets.size()==before&&lib.errors.size()==errorsBefore){if(keep.empty()&&ext==".swzip"){Preset p;p.name=stem(label);p.source=label;p.format="empty-workspace";p.emptyPayload=true;lib.presets.push_back(p);return true;}err="No recognized preset members in ZIP container";return false;}
  return true;}
 if(raw.size()>maxFile){err="Single preset/bank size limit exceeded";return false;}
 if(raw.size()>=4&&!std::memcmp(raw.data(),"sbf\0",4)){
  if(raw.size()<9||std::memcmp(raw.data(),"sbf\0" "0920\0",9)){err="Unimplemented legacy SBF version";return false;}
  if(raw.size()<1033){err="Truncated SBF header";return false;}const uint32_t count=le32(&raw[1029]);const std::string bank=cstrField(&raw[9],1020);
  if(raw.size()==1033){Preset p;p.name=bank.empty()?stem(label):bank;p.source=label;p.format="empty-sbf";p.declaredCount=int(count);p.emptyPayload=true;lib.presets.push_back(p);return true;}
  /* 722 (stage 8, Laniakea Sounds banks): public ids 0..721 in order — anticlick/osc_all_pt/lfo_all_rt absent. Checked over
     1910 records of 15 banks: every value in [0,1], every choice in range, pitch/bend at centre; layout is the 714 prefix extended. */
  if(count!=442&&count!=706&&count!=711&&count!=714&&count!=722){err="Unverified SBF positional schema: "+std::to_string(count);return false;}
  const size_t stride=277+4*size_t(count);
  constexpr size_t nativeSbfReadLimit=0x63887;
  if(lib.sbfFileBuffer.empty())lib.sbfFileBuffer.resize(nativeSbfReadLimit,0);
  std::copy_n(raw.begin(),std::min(raw.size(),lib.sbfFileBuffer.size()),lib.sbfFileBuffer.begin());
  const bool writerTail=raw.size()+2==1033+128*stride;
  const size_t prefixEnd=1033+128*stride;
  const size_t nativeEnd=std::min(raw.size(),nativeSbfReadLimit);
  const size_t appendixBytes=nativeEnd>prefixEnd?nativeEnd+2-prefixEnd:0;
  const size_t performanceEntries=std::min<size_t>(384,(appendixBytes+3)/4);
  const int performanceArrays=int((performanceEntries+127)/128);


  for(int index=0;index<128;index++){const size_t start=1033+size_t(index)*stride;if(start+277>raw.size()){lib.errors.push_back({label,index,"Missing/truncated legacy record header"});continue;}
   const std::string name=cstrField(&raw[start],277);const size_t available=std::min<size_t>(count,(raw.size()-start-277)/4);std::vector<float> v(available);for(size_t i=0;i<available;i++)v[i]=lef(&raw[start+277+4*i]);
   Preset p=positional(name,v,label,"sbf-0920",int(count));p.index=index;for(size_t i=0;i<v.size();i++){const float effective=nativeParameterEngineValue(int(i),v[i]);if(std::memcmp(&effective,&v[i],4)){p.warnings.push_back("Native SBF parameter normalization changes effective playback values; raw values and diagnostics retained");break;}}p.bank=bank;p.metadata.type=json::Value::Object;p.metadata.set("bank",json::Value::str(bank));if(!p.warnings.empty())p.metadata.set("spirebridge_sbf_parameter_normalization",json::Value::str(p.warnings.back()));
   if(performanceArrays){p.sbfPerformanceArrays=performanceArrays;json::Value bytes=json::Value::array();
    for(int k=0;k<performanceArrays;k++){const size_t off=prefixEnd-2+4*(size_t(index)+128*size_t(k));
     if(size_t(index)+128*size_t(k)>=performanceEntries){bytes.items.push_back(json::Value::str(""));continue;}
     const int signedByte=raw[off]<128?int(raw[off]):int(raw[off])-256;p.sbfPerformance[k]=int8_t(signedByte);p.sbfPerformanceMask|=uint8_t(1u<<k);
     const float value=float(signedByte);if(value<0||value>1)p.rangeViolations.push_back({schema::parameters[722+k].name,value});
     std::string hex;constexpr char digits[]="0123456789abcdef";for(size_t j=0;j<std::min<size_t>(4,nativeEnd-off);j++){hex+=digits[raw[off+j]>>4];hex+=digits[raw[off+j]&15];}bytes.items.push_back(json::Value::str(hex));}
    p.metadata.set("legacy_performance_hex",bytes);}

   if(available<count){p.incomplete=true;p.warnings.push_back("Partial legacy tail; missing bytes have not been inferred or padded");
    if(writerTail&&index==127&&available+1==count){
     p.sbfTailResolved=true;p.sbfTailValue=lef(&lib.sbfFileBuffer[start+277+4*available]);
     const float effectiveTail=nativeParameterEngineValue(int(available),p.sbfTailValue);if(std::memcmp(&effectiveTail,&p.sbfTailValue,4)&&!p.metadata.get("spirebridge_sbf_parameter_normalization")){p.warnings.push_back("Native SBF parameter normalization changes effective playback values; raw values and diagnostics retained");p.metadata.set("spirebridge_sbf_parameter_normalization",json::Value::str(p.warnings.back()));}
     p.sbfTailOrigin=lib.previousSbfSource.empty()?"zero-initialized SBF reader buffer":lib.previousSbfSource;
     const std::string warning="Playback tail uses Native retained-buffer semantics; high two bytes absent in file; context: "+p.sbfTailOrigin;
     p.warnings.push_back(warning);p.metadata.set("spirebridge_sbf_tail_resolution",json::Value::str(warning));
    }
    lib.errors.push_back({label,index,"Partial record: "+std::to_string(available)+"/"+std::to_string(count)+" complete values, "+std::to_string(raw.size()-start-277-available*4)+" trailing bytes preserved; no defaults inferred"});}
   lib.presets.push_back(std::move(p));}
  lib.previousSbfSource=label;
  if(raw.size()>prefixEnd+1534||(!performanceArrays&&raw.size()>prefixEnd))lib.errors.push_back({label,-1,"Unexpected trailing SBF data retained in original source; schema not extended automatically"});
  return true;}
 if((ext==".spf"||ext==".spf2")&&raw.size()<=256&&!raw.empty()&&raw[0]!='{'&&raw[0]!='<'&&raw[0]!='['){
  std::string text((const char*)raw.data(),raw.size());bool printable=true;for(unsigned char c:text)printable=printable&&(c>=0x20||c=='\n'||c=='\r'||c=='\t');
  std::string t=text;while(!t.empty()&&std::isspace((unsigned char)t.back()))t.pop_back();size_t b=0;while(b<t.size()&&std::isspace((unsigned char)t[b]))b++;t=t.substr(b);
  bool tp=!t.empty()&&t.size()<=128;for(unsigned char c:t)tp=tp&&c>=0x20&&c!=0x7f;
  if(printable&&tp){Preset p;p.name=t;p.source=label;p.format="text-placeholder";p.metadataOnly=true;p.warnings.push_back("Name-only text placeholder; not a verified native preset serialization");lib.presets.push_back(p);return true;}}
 if(ext==".spf"){if(raw.size()<277||(raw.size()-277)%4){err="Unverified/truncated raw SPF size";return false;}const size_t count=(raw.size()-277)/4;
  if(!(count==0||count==442||count==711||count==714)){err="Unverified raw SPF positional count: "+std::to_string(count);return false;}
  std::vector<float> v(count);for(size_t i=0;i<count;i++)v[i]=lef(&raw[277+4*i]);Preset p=positional(cstrField(raw.data(),277),v,label,"spf-legacy-raw",int(count));lib.presets.push_back(p);return true;}
 if(raw.size()>=4&&!std::memcmp(raw.data(),"CcnK",4)){
  if(raw.size()<28){err="Truncated VST preset header";return false;}const size_t declared=size_t(be32(&raw[4]))+8;
  if(declared!=raw.size()){err="VST length mismatch: header "+std::to_string(declared)+", actual "+std::to_string(raw.size());return false;}
  if(std::memcmp(&raw[16],"Spr2",4)){err="VST preset belongs to another/unknown plugin: "+pyBytesRepr(&raw[16],4);return false;}
  const char*kind=(const char*)&raw[8];
  if(!std::memcmp(kind,"FPCh",4)||!std::memcmp(kind,"FBCh",4)){const bool program=!std::memcmp(kind,"FPCh",4);const size_t off=program?56:156;if(raw.size()<off+4){err="Truncated VST chunk header";return false;}
   const size_t size=be32(&raw[off]);if(size!=raw.size()-off-4){err="VST chunk payload size mismatch";return false;}json::Value doc;if(!inflateChunk(&raw[off+4],size,doc,err))return false;
   std::string name;if(program)name=cstrField(&raw[28],28);Preset p;if(!fromJson(doc,label,program?"FPCh":"FBCh",program?&name:nullptr,p,err))return false;lib.presets.push_back(std::move(p));return true;}
  if(!std::memcmp(kind,"FxCk",4)){const uint32_t count=be32(&raw[24]);if(raw.size()!=56+size_t(count)*4){err="VST parameter payload size mismatch";return false;}
   if(!positionalCountKnown(count)){err="Unsupported positional schema: "+std::to_string(count)+" values; supported observed counts: 442,711,714,725";return false;}
   std::vector<float> v(count);for(size_t i=0;i<count;i++)v[i]=bef(&raw[56+4*i]);lib.presets.push_back(positional(cstrField(&raw[28],28),v,label,"FxCk",int(count)));return true;}
  if(!std::memcmp(kind,"FxBk",4)){const uint32_t count=be32(&raw[24]);size_t pos=156;if(count<1||count>4096){err="Invalid VST bank program count";return false;}
   for(uint32_t i=0;i<count;i++){if(pos+8>raw.size()||std::memcmp(&raw[pos],"CcnK",4)){err="Truncated VST bank program";return false;}const size_t size=size_t(be32(&raw[pos+4]))+8;if(pos+size>raw.size()){err="Truncated VST bank program";return false;}
    std::vector<uint8_t> sub(raw.begin()+long(pos),raw.begin()+long(pos+size));decode(sub,label+"!program"+std::to_string(i),lib,depth+1);pos+=size;}
   if(pos!=raw.size()){err="Unexpected trailing VST bank data";return false;}return true;}
  err="Unknown VST state container";return false;}
 if((raw.size()>=5&&!std::memcmp(raw.data(),"<?xml",5))||(raw.size()>=6&&!std::memcmp(raw.data(),"bplist",6))){std::vector<uint8_t> vst;
  if(!(raw[0]=='<'?xmlPlistVstdata(raw,vst,err):binaryPlistVstdata(raw,vst,err)))return false;decode(vst,label+"!vstdata",lib,depth+1);return true;}
 size_t first=0;while(first<raw.size()&&std::isspace(raw[first]))first++;
 if(first<raw.size()&&raw[first]=='{'){json::Value doc;json::Parser parser;if(!parser.parse((const char*)raw.data(),raw.size(),doc)){err="Malformed JSON preset";return false;}
  if(doc.type!=json::Value::Object){err="Preset JSON must be an object";return false;}if(const json::Value*ir=doc.get("ir_version")){err=irRefusal(doc,*ir);return false;}
  Preset p;const auto*params=doc.get("parameters");if(!fromJson(doc,label,params&&params->type==json::Value::Object?"spf2-json":"native-state-json",nullptr,p,err))return false;lib.presets.push_back(std::move(p));return true;}
 {json::Value doc;std::string e;if(inflateChunk(raw.data(),raw.size(),doc,e)){Preset p;if(fromJson(doc,label,"native-state-base64",nullptr,p,err)){lib.presets.push_back(std::move(p));return true;}return false;}}
 if(raw.size()>=4&&!std::memcmp(raw.data(),"spf\0",4)){err="Legacy SPF recognized; binary layout has not yet been verified against a native export";return false;}
 err="Unrecognized preset signature; no positional schema guessed";return false;
}
inline void decode(const std::vector<uint8_t>&raw,const std::string&label,Library&lib,int depth){
 if(depth>4){lib.errors.push_back({label,-1,"Container nesting limit exceeded"});return;}
 if(raw.size()>maxArchive){lib.errors.push_back({label,-1,"Container size limit exceeded"});return;}
 std::string err;if(!decodeOne(raw,label,lib,depth,err))lib.errors.push_back({label,-1,err});
}
inline bool readFile(const std::string&path,std::vector<uint8_t>&out,std::string&err){FILE*f=std::fopen(path.c_str(),"rb");if(!f){err="cannot open file";return false;}
 std::fseek(f,0,SEEK_END);long n=std::ftell(f);std::fseek(f,0,SEEK_SET);if(n<0||size_t(n)>maxArchive){std::fclose(f);err="Container size limit exceeded";return false;}out.resize(size_t(n));const size_t got=n?std::fread(out.data(),1,size_t(n),f):0;std::fclose(f);if(got!=size_t(n)){err="read error";return false;}return true;}
inline void readPath(const std::string&path,Library&lib){std::vector<uint8_t> raw;std::string err;if(!readFile(path,raw,err)){lib.errors.push_back({path,-1,err});return;}decode(raw,path,lib,0);}
// ---------- playable values ----------
// The 714/725 public values the engine needs, or an exact reason why this preset cannot be played.
inline bool playableValues(const Preset&p,std::vector<float>&out,std::string&reason,bool allowRetainedSbfTail=true,bool applySbfParameterNormalization=true){
 // File loading uses Native descriptor rules before graph validation. Raw Preset
 // values, range diagnostics and re-export remain unchanged. This runs off RT.
 if(applySbfParameterNormalization&&p.format=="sbf-0920"){
  Preset effective=p;effective.rangeViolations.clear();
  for(size_t i=0;i<effective.values.size();i++)effective.values[i]=nativeParameterEngineValue(int(i),effective.values[i]);
  if(effective.sbfTailResolved)effective.sbfTailValue=nativeParameterEngineValue(int(effective.values.size()),effective.sbfTailValue);
  noteRange(effective);for(int k=0;k<3;k++)if((effective.sbfPerformanceMask&(1u<<k))&&(effective.sbfPerformance[k]<0||effective.sbfPerformance[k]>1))effective.rangeViolations.push_back({schema::parameters[722+k].name,float(effective.sbfPerformance[k])});
  return playableValues(effective,out,reason,allowRetainedSbfTail,false);
 }
 if(p.metadataOnly||p.emptyPayload){reason=p.emptyPayload?"empty payload: no sound parameters":"metadata only: no sound parameters";return false;}
 const bool resolved=p.incomplete&&p.sbfTailResolved&&allowRetainedSbfTail;
 if(p.incomplete&&!resolved){reason="partial record: missing values are not inferred";return false;}
 if(resolved&&(!std::isfinite(p.sbfTailValue)||p.sbfTailValue<0||p.sbfTailValue>1)){reason="Native retained SBF tail is non-finite or outside normalized range";return false;}
 if(!p.rangeViolations.empty()){reason="value outside the normalized range: "+p.rangeViolations[0].first;return false;}
 if(p.nameKeyed){ /* Spire does not store the performance values (wheels, global pitch/rate offsets) in SPF2: neutral schema defaults */
  static const char*transient[]={"bend_wheel","mod_wheel","osc_all_pt","lfo_all_rt"};std::vector<float> v=p.values;std::vector<bool> have=p.present;
  for(auto t:transient){const int id=indexOfName(t);if(id>=0&&!have[size_t(id)]){v[size_t(id)]=float(schema::parameters[id].defaultNormalized);have[size_t(id)]=true;}}
  int n=0;for(bool b:have)n+=b;if(n==schema::parameter_count&&p.unmapped.empty()){out=v;return true;}}
 if(p.nameKeyed){int n=p.completeCount();if(n!=schema::parameter_count){for(int i=0;i<schema::parameter_count;i++)if(!p.present[i]){reason="missing parameter: "+std::string(schema::parameters[i].name)+" ("+std::to_string(schema::parameter_count-n)+" missing)";break;}return false;}
  if(!p.unmapped.empty()){reason="unknown parameter name: "+p.unmapped[0];return false;}out=p.values;return true;}
 if(p.declaredCount==442||p.declaredCount==706||p.declaredCount==711||p.declaredCount==722||(p.declaredCount==714&&p.format=="sbf-0920")){const int n=p.declaredCount;out=p.values;if(resolved)out.push_back(p.sbfTailValue);const int supplied=int(out.size());out.resize(schema::parameter_count);for(int i=supplied;i<schema::parameter_count;i++)out[size_t(i)]=float(schema::parameters[i].defaultNormalized);
  // Native short-442 public defaults (Micro SK): enum defaults use k * float(1/999),
  // whereas schema display defaults are rounded decimal strings.
  if(n==442)for(int id:{523,524,526,627,628,630,652,657})out[size_t(id)]=float(std::round(schema::parameters[id].defaultNormalized*999.0))*(1.f/999.f);
  for(int k=0;k<3;k++)if(p.sbfPerformanceMask&(1u<<k))out[size_t(722+k)]=float(p.sbfPerformance[k]);
  return true;} /* 722: anticlick, osc_all_pt, lfo_all_rt; 711: also warm/boost/soft, macros, pitch, wheels — schema defaults.
   706 (Reveal Sound Arp Demo): ids 0..705 in order, every value in [0,1]; Native given the 706-value list = schema defaults (rel 0, 5 presets).
   711 checked against Native given the same 711-value list (8 presets of 2 banks: rel 0 with warm 1/boost 1/soft 0, other choices .07–.63). */
 if(p.declaredCount!=714&&p.declaredCount!=725){reason="parameter schema with "+std::to_string(p.declaredCount)+" values: no verified defaults for the newer parameters";return false;}
 out=p.values;if(resolved)out.push_back(p.sbfTailValue);return true;}
// ---------- writers ----------
// FXP chunk program (formats.py export_fxp): native-state JSON (template, or the source native state with its unknown
// fields), raw DEFLATE level 9, base64 + NUL, FPCh header. values: 725 public values.
inline std::vector<uint8_t> exportFxp(const std::string&name,const std::vector<double>&values,const std::vector<uint8_t>*integer,const json::Value*sourceState,const json::Value*metadata,std::string&err){
 std::vector<uint8_t> out;if(values.size()!=size_t(schema::parameter_count)){err="FXP export needs all 725 values";return out;}
 json::Value doc;
 if(sourceState&&sourceState->type==json::Value::Object){doc=*sourceState;}
 else{json::Parser parser;if(!parser.parse(schema::native_state_template,std::strlen(schema::native_state_template),doc)){err="native state template";return out;}
  if(metadata&&metadata->type==json::Value::Object){json::Value*pm=doc.get("preset_meta");if(pm&&pm->type==json::Value::Object)for(auto&f:pm->fields)if(const json::Value*v=metadata->get(f.first.c_str()))f.second=*v;}}
 json::Value params=json::Value::array();for(size_t k=0;k<values.size();k++)params.items.push_back(integer&&k<integer->size()&&(*integer)[k]&&values[k]==std::floor(values[k])?json::Value::integer((long long)values[k]):json::Value::real(values[k]));
 json::Value*preset=doc.get("preset");if(!preset||preset->type!=json::Value::Object){json::Value o;o.type=json::Value::Object;preset=&doc.set("preset",o);}preset->set("params",params);
 json::Value*pm=doc.get("preset_meta");if(!pm||pm->type!=json::Value::Object){json::Value o;o.type=json::Value::Object;pm=&doc.set("preset_meta",o);}pm->set("name",json::Value::str(name));
 // Keep recovery provenance when the caller explicitly materializes a partial
 // SBF record; ordinary native exports are byte-for-byte unchanged.
 if(metadata)for(const char*key:{"spirebridge_sbf_tail_resolution","spirebridge_sbf_parameter_normalization"})if(const auto*v=metadata->get(key))pm->set(key,*v);
 const std::string text=json::dump(doc);const auto z=deflateRaw(text);std::string payload=b64encode(z.data(),z.size());payload+='\0';
 std::vector<uint8_t> body;auto put=[&](const void*p,size_t n){body.insert(body.end(),(const uint8_t*)p,(const uint8_t*)p+n);};auto be=[&](uint32_t v){uint8_t b[4]={uint8_t(v>>24),uint8_t(v>>16),uint8_t(v>>8),uint8_t(v)};put(b,4);};
 put("FPCh",4);be(1);put("Spr2",4);be(1);be(725);std::string nm=name.substr(0,27);nm.resize(28,'\0');put(nm.data(),28);be(uint32_t(payload.size()));put(payload.data(),payload.size());
 out.insert(out.end(),{'C','c','n','K'});const uint32_t len=uint32_t(body.size());out.push_back(uint8_t(len>>24));out.push_back(uint8_t(len>>16));out.push_back(uint8_t(len>>8));out.push_back(uint8_t(len));out.insert(out.end(),body.begin(),body.end());return out;}
// Default export preserves stored numbers/schema defaults (Python parity).
// Explicit SBF normalization exports effective engine values, retaining provenance metadata.
inline bool exportValues(const Preset&p,std::vector<double>&out,std::vector<uint8_t>&integer,std::vector<int>*defaulted,std::string&err,bool allowRetainedSbfTail=false,bool allowSbfParameterNormalization=false){
 if(allowSbfParameterNormalization&&p.format=="sbf-0920"){
  bool changed=false;for(size_t i=0;i<p.values.size();i++){float v=nativeParameterEngineValue(int(i),p.values[i]);changed=changed||std::memcmp(&v,&p.values[i],4)!=0;}
  if(p.sbfTailResolved){float v=nativeParameterEngineValue(int(p.values.size()),p.sbfTailValue);changed=changed||std::memcmp(&v,&p.sbfTailValue,4)!=0;}
  if(changed){std::vector<float>v;if(!playableValues(p,v,err,allowRetainedSbfTail))return false;
   Preset canonical=p;canonical.values=v;canonical.exact.clear();canonical.exactInteger.clear();canonical.rangeViolations.clear();canonical.incomplete=canonical.sbfTailResolved=false;canonical.declaredCount=schema::parameter_count;
   if(defaulted)for(int i=p.declaredCount;i<schema::parameter_count;i++)if(i<722||!(p.sbfPerformanceMask&(1u<<(i-722))))defaulted->push_back(i);
   return exportValues(canonical,out,integer,nullptr,err,false,false);
  }
 }
 if(!p.rangeViolations.empty()){err="Positional native export refused: values outside nominal range require an explicit interpretation rule";return false;}
 if(!p.unmapped.empty()){err="Cannot encode unnamed/native-index-unknown parameters in positional state: "+p.unmapped[0];return false;}
 const bool resolved=p.incomplete&&p.sbfTailResolved&&allowRetainedSbfTail;
 if(p.incomplete&&!resolved){err="Incomplete record";return false;}
 if(resolved&&(!std::isfinite(p.sbfTailValue)||p.sbfTailValue<0||p.sbfTailValue>1)){err="Invalid Native retained SBF tail";return false;}out.assign(schema::parameter_count,0.0);integer.assign(schema::parameter_count,0);
 for(int i=0;i<schema::parameter_count;i++){bool have=p.nameKeyed?p.present[i]:size_t(i)<p.values.size();
  if(have){out[i]=p.exact.empty()?double(p.values[i]):p.exact[i];integer[i]=p.exactInteger.empty()?0:p.exactInteger[i];}else if(i>=722&&i<725&&(p.sbfPerformanceMask&(1u<<(i-722)))){out[i]=double(p.sbfPerformance[i-722]);integer[i]=1;}else if(resolved&&size_t(i)==p.values.size()){out[i]=double(p.sbfTailValue);}else{out[i]=schema::parameters[i].defaultNormalized;integer[i]=schema::parameters[i].defaultIsInteger;if(defaulted)defaulted->push_back(i);}}
 return true;}
inline std::string xmlEscape(const std::string&s){std::string o;for(char c:s){if(c=='&')o+="&amp;";else if(c=='<')o+="&lt;";else if(c=='>')o+="&gt;";else o+=c;}return o;}
// .aupreset (formats.py export_aupreset): XML plist with the FXP as vstdata (base64 wrapped at 76 chars like plistlib).
inline std::string exportAupreset(const std::string&name,const std::vector<uint8_t>&fxp){
 std::string b=b64encode(fxp.data(),fxp.size()),data;for(size_t i=0;i<b.size();i+=68){data+="\t";data+=b.substr(i,68);data+="\n";}
 auto integer=[](uint32_t v){return std::to_string(v);};const uint32_t manu=uint32_t('R')<<24|uint32_t('v')<<16|uint32_t('s')<<8|uint32_t('d'),sub=uint32_t('s')<<24|uint32_t('p')<<16|uint32_t('r')<<8|uint32_t('2'),type=uint32_t('a')<<24|uint32_t('u')<<16|uint32_t('m')<<8|uint32_t('u');
 return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n<plist version=\"1.0\">\n<dict>\n"
  "\t<key>ProgramNumber</key>\n\t<integer>0</integer>\n\t<key>manufacturer</key>\n\t<integer>"+integer(manu)+"</integer>\n\t<key>name</key>\n\t<string>"+xmlEscape(name)+"</string>\n"
  "\t<key>subtype</key>\n\t<integer>"+integer(sub)+"</integer>\n\t<key>type</key>\n\t<integer>"+integer(type)+"</integer>\n\t<key>version</key>\n\t<integer>1</integer>\n\t<key>vstdata</key>\n\t<data>\n"+data+"\t</data>\n</dict>\n</plist>\n";}
}}


// ---- player_session.h ----

// Stage 7: the player/editor session. One engine instance driven like a plugin host drives Spire:
//  - load():          cold preset load into a freshly instantiated engine (engine_setup.h), with the exact failure reason;
//  - setParameter():  a live edit; the editor side prepares resources (other voice family, alternate source model,
//                     source silent at load) off the audio thread, the queue applies it at the next block;
//  - selectPreset():  preset change on a running instance with Native's measured sequence (internal note release,
//                     voicing, FX ring clear, source model/enable switches, then every changed value) and, when that
//                     sequence cannot be applied completely, an explicit fallback to a cold load of the target;
//  - midi()/render(): MIDI for the next block and the audio callback.
// This class is single-threaded (editor and audio calls from one thread, e.g. offline rendering or tests).
// RealtimePlayer (realtime_player.h) puts lock-free queues in front of it for a real audio thread.

// ---- session_core.h ----

// Stage 7: the editor/audio split shared by PlayerSession (single-threaded) and RealtimePlayer (audio thread + editor).
// Editor side (off the audio thread, may allocate): prepareEdit / prepareSwitch prepare only objects the render does not
// use until the queued edit or the switch takes them (the engine's two-phase contract).
// Audio side: applySwitch (no allocation, no lock): Native's measured preset-change order, every changed value through
// ParameterControl::applyDirect.

// ---- engine_setup.h ----

// Stage 7: one engine setup from public parameters (725 or legacy 714), shared by the player, the CLI and tests.
// Same call sequence as the validated research renderers (render_poly_post / benchmark_voice_engine) for a cold preset
// load into a freshly instantiated plugin, without research switches. Off the audio thread only (allocates).

// ---- graph_parameter_binding.h ----

// ---- voice_graph.h ----

#if defined(__SSE2__)
#include <emmintrin.h>
#endif

// ---- classic_group.h ----

// ---- classic_oscillator.h ----

#include <array>
#include <complex>
#include <cmath>
#include <algorithm>

// ---- classic_fundamental_controls.h ----

#include <algorithm>
#include <cmath>
namespace spirebridge {
// Scalar first-harmonic level characteristic, NOT stored waves/notes.
// Remaining native harmonic response, phase and aliasing are not reproduced.
inline float classicFundamentalScaleAtBand(int index){
 static constexpr float scale[128]={
 0.6558078191f,0.655807843f,0.6558078645f,0.6558078868f,0.6558079185f,0.655808493f,0.6558085291f,0.6558085687f,
 0.6558086094f,0.6558086531f,0.6558087061f,0.655808764f,0.6558088275f,0.6558088973f,0.6558089811f,0.6558090717f,
 0.6558091695f,0.6558101904f,0.65581031f,0.6558104482f,0.6558106024f,0.6558107832f,0.6558109629f,0.655811174f,
 0.6558126882f,0.6558129452f,0.6558132409f,0.6558135633f,0.6558139013f,0.655815949f,0.655816413f,0.6558168856f,
 0.6558174473f,0.6558200628f,0.6558207409f,0.6558214941f,0.6558247035f,0.6558256313f,0.6558266495f,0.6558305802f,
 0.6558319007f,0.6558364161f,0.6558379346f,0.655843192f,0.6558452309f,0.6558511626f,0.6558536175f,0.6558606852f,
 0.6558680806f,0.6558714576f,0.6558799577f,0.6558896543f,0.6559002274f,0.6559106449f,0.6559230217f,0.6559358562f,
 0.6559502148f,0.6559648198f,0.6559827185f,0.6560078186f,0.6560276581f,0.6560496738f,0.6560799857f,0.6561206346f,
 0.6561576947f,0.6561843053f,0.6562337856f,0.6562768284f,0.6563280374f,0.6563877862f,0.6564621787f,0.6565494902f,
 0.6566183438f,0.6567443119f,0.6568384474f,0.6569512301f,0.6571067983f,0.6572677257f,0.6574328785f,0.6575518767f,
 0.6578119017f,0.657969964f,0.6583687849f,0.6585706443f,0.6587866987f,0.6594133481f,0.6598319132f,0.6603258023f,
 0.6608343959f,0.6614511006f,0.6621761093f,0.6621693951f,0.6630708411f,0.664307499f,0.6659905228f,0.6659467873f,
 0.667975621f,0.6704942696f,0.6815327358f,0.6943826323f,0.7037303631f,0.71540977f,0.7231022978f,0.7302224243f,
 0.7401637413f,0.7457310519f,0.7552357013f,0.7592676019f,0.7629318149f,0.7707467831f,0.7730236502f,0.7750552813f,
 0.7768545488f,0.7818135472f,0.7825310622f,0.7831459063f,0.7836657782f,0.7840985533f,0.7861023332f,0.7858973781f,
 0.7857359168f,0.7856130323f,0.7855238267f,0.7854632129f,0.7854258843f,0.7854365743f,0.7854030014f,0.7853981752f};
 return scale[std::clamp(index,0,127)];
}
inline float classicFundamentalScale(double hz){
 if(!std::isfinite(hz)||hz<=0)return 0;
 float pitch=float(69.+12.*std::log2(hz/440.));
 return classicFundamentalScaleAtBand(int(std::clamp(pitch,0.f,127.f)));
}
}



// ---- classic_response_controls.h ----

// Approximate shared Classic spectral-response model; not original source code.
// Four smooth magnitude-response parameters and four odd phase-polynomial
// coefficients per pitch band. No waveform, note sample or harmonic array stored.
namespace spirebridge {
inline constexpr double classic_response[128][8]={
 {1.04163795029528,2.08350292999955,0.517222878041279,12.9618034630937,0.78070096029918,-3.05424657225454,4.97482987077974,-2.91369943841499},
 {0.910685965861269,7.07955888753471,0.608060645850129,20.3687038061231,0.743995147768887,-2.64730854094654,3.69684020949649,-1.56965451586639},
 {0.82525478998593,9.2283789263358,0.701199290651059,36.6665339085655,0.698576350684458,-2.08648325868384,1.96704099878582,-0.0434017498634905},
 {0.717408428485878,8.87390405481528,0.800545204112022,70.8714525870458,0.651100315158403,-1.58280277077496,0.828066784941678,0.524745942296538},
 {0.585346264833483,7.00538717764213,0.90425806563322,100,0.617665758623595,-1.4008195302433,0.960004859162209,-0.0695332954863136},
 {3.01164095961006,40.3961462779492,0.905485803896967,9.13310757469518,1.00447817724076,-5.91027676615979,8.88944763796834,-4.03138878518341},
 {2.96473409513089,48.2287088373943,0.959329894919077,47.5597112013232,0.965261262933971,-5.19808511956205,7.29683035549983,-3.15350002312514},
 {2.58973840553756,39.7389424787437,0.975312375301246,75.2187602771716,0.933343795992211,-4.66196278675289,6.26019095204695,-2.66769868115728},
 {2.23459612885994,31.9074320098718,0.982232612532182,99.9999999999995,0.899353456953759,-4.15827121126466,5.33304209096431,-2.23214488372705},
 {1.90790740118588,25.0815016855885,0.984220539143792,99.9999999999746,0.865310687987231,-3.70677908581735,4.55547476618622,-1.87795759487444},
 {1.62197493874816,19.76464392862,0.985682093556156,100,0.83121436714834,-3.30044989056945,3.89702595731876,-1.58549224571258},
 {1.37283368760028,15.6340766713952,0.986793682010373,100,0.796611942437029,-2.92696927352868,3.31634631912104,-1.327683254332},
 {1.15656385049575,12.4260348781661,0.987793295124729,100,0.761796435359644,-2.58467189499534,2.80415879405299,-1.10062821354989},
 {0.968453329703281,9.92729083979661,0.988195698129875,100,0.727049696263036,-2.2722745307271,2.35366365475475,-0.901650891441087},
 {0.805721038051117,7.96642001561654,0.988998519873881,100,0.692713486448776,-1.98957553517478,1.96204407254865,-0.730650218598179},
 {0.663372444637219,6.41411719561279,0.98882213601902,100,0.658986930468194,-1.73480679054597,1.62270549508707,-0.584129915285922},
 {0.540103539138395,5.16059888607445,0.989592244079235,100,0.625982488404982,-1.50550539777427,1.32832987488096,-0.458440873654725},
 {1.62724607214309,19.9454130104185,0.986052824493559,100,0.836253599819602,-3.35324330912359,4.0283517740234,-1.6808272450469},
 {1.37756156366778,15.8149292101666,0.986878965775446,100,0.801028644182228,-2.97177236141395,3.42636491485314,-1.40726298624413},
 {1.16160203991858,12.6038286679058,0.988297610338529,100,0.765566091203846,-2.6211617667593,2.89197159101869,-1.16392017158694},
 {0.9729876886812,10.105808649599,0.988413930295074,100,0.730475892821093,-2.30453898066066,2.43069919400752,-0.957088002570843},
 {0.809353935889206,8.14909705211988,0.988486103393957,100,0.695691344511608,-2.01621393589227,2.02437366552962,-0.775369128784727},
 {0.667386789676037,6.60027037392794,0.98878975035885,100,0.661615271289715,-1.7571470229543,1.67412604780236,-0.621086001672555},
 {0.544091804571838,5.3543549466335,0.989636956435943,100,0.62834301147005,-1.52460872281802,1.37159732329167,-0.489517037299393},
 {1.16007643693002,12.7423361356111,0.988105412498182,100,0.765529153344734,-2.61822717670268,2.8901659098887,-1.16594400154051},
 {0.972467936871041,10.256039321411,0.988539810764542,100,0.730301424203949,-2.30065080807032,2.42602522214975,-0.956707693538917},
 {0.80936096088388,8.31250398059496,0.988566736975421,100,0.695541159704909,-2.01339677414068,2.02238110308246,-0.776639897417741},
 {0.66740208076356,6.77910525852678,0.988389136264353,100,0.661446209365451,-1.75470760646255,1.672817360994,-0.622546365161223},
 {0.545312562066258,5.54473836052799,0.990081442774189,100,0.628181885496791,-1.5228578998818,1.37189588154694,-0.491957346489172},
 {0.952650961210354,10.1615184395946,0.989185201060603,99.9999999999999,0.725385506882363,-2.25503600918,2.35382643946656,-0.921040665374915},
 {0.79187327001112,8.28959242041466,0.988367473208961,100,0.690850357403956,-1.97393146817294,1.96395444188831,-0.749023247734716},
 {0.654676191964269,6.80012773099361,0.990332094470005,100,0.656759985065589,-1.717890178865,1.61852978900908,-0.596447180073261},
 {0.532011813932666,5.62847578904826,0.988906719722136,100,0.623780419811784,-1.49179549470614,1.3297686066797,-0.472814896055792},
 {0.818314744865628,8.7669691288096,0.987832345235071,100,0.696110134502614,-2.01283260021173,2.01202141108168,-0.767741920604485},
 {0.677851273579782,7.23116283306676,0.989450118623992,100,0.661982245559906,-1.75368369152415,1.66201863913043,-0.613752032190258},
 {0.554810992632719,6.01772718055074,0.990389388677004,100,0.62863099783409,-1.52066764461886,1.35863836148007,-0.481659203877196},
 {0.774731302934866,8.4179399262702,0.990066064472276,100,0.684239753581665,-1.91623995017312,1.86921269538888,-0.699215423524255},
 {0.639225610092498,7.01757045194469,0.990247244753849,100,0.650604468519071,-1.66939020043232,1.54470271312331,-0.559484492909616},
 {0.520645614987536,5.9164055666529,0.99009797539991,100,0.617709511649005,-1.44689971452976,1.26170072569813,-0.438316729634506},
 {0.682212739187982,7.64749503039753,0.989289094610276,100,0.660596833727975,-1.73713442560596,1.6232674147236,-0.588366944737588},
 {0.55878277914431,6.47864512169903,0.989268921644468,100,0.627658471836665,-1.50998002550108,1.33532902147977,-0.466964793574728},
 {0.690703117128027,7.92563305427777,0.989020097667049,100,0.6616438717457,-1.74240831875505,1.62412667816259,-0.585679595469022},
 {0.567626562282807,6.75344469023575,0.990058802318776,100,0.628695524778839,-1.51466345922624,1.3357461256479,-0.46453307249768},
 {0.673433505767609,7.89991585423021,0.991503205056045,100,0.655355266274652,-1.6943724472669,1.55397002675962,-0.55190338858357},
 {0.551278083291543,6.826604380564,0.990249783599001,100,0.622609407257935,-1.47167211725251,1.27474946765506,-0.435188915823645},
 {0.631230169310158,7.74508762001798,0.989719482810936,100,0.643508528445135,-1.60932951077561,1.43979842863572,-0.500709224722124},
 {0.51719050697504,6.76295551485906,0.991364123547801,100,0.610994124260376,-1.39438707526045,1.17354894327173,-0.390035243072423},
 {0.574039775365982,7.4337687814351,0.988922086399063,96.9508876071016,0.627111544044171,-1.49675050626221,1.29393485404717,-0.437221520972593},
 {0.621181219121709,7.97578418078702,0.988479126849867,93.0736104686879,0.639371379275028,-1.57665799370531,1.38703721486151,-0.472754207236823},
 {0.508833226770979,6.98307209368529,0.991389092955146,90.8590001773931,0.607025950164068,-1.36544713898219,1.12868968385238,-0.366917185138061},
 {0.540597255655449,7.37647503462277,0.990567769464242,87.306422539758,0.615830184141167,-1.41933283197795,1.18888104607507,-0.389167485398},
 {0.560241518910042,7.75837436016313,0.986201655267406,83.6782159144472,0.621800054729029,-1.45565453230566,1.2268096195355,-0.401209396618805},
 {0.574409838367215,8.0202573567919,0.985280995533678,80.4534463273169,0.625421142722162,-1.47806768627629,1.25091920142804,-0.40946636749355},
 {0.584591090156176,8.14421680878114,0.988662348805923,77.6474172049291,0.626239291351912,-1.47888490168964,1.23975850932356,-0.399335165933277},
 {0.585114318958391,8.26252852621059,0.989022471835602,74.7827645432325,0.625728683962776,-1.47444204793319,1.23167112636989,-0.394910224724133},
 {0.57650603843265,8.4001141473561,0.98599206995468,71.8489574899874,0.623416718789873,-1.45763198947677,1.2066525912705,-0.382296095710107},
 {0.567179051951489,8.39425351869803,0.988468827320845,69.3456305800203,0.620025212205126,-1.43688631378139,1.18573669975787,-0.37636044749462},
 {0.550494562765269,8.42816823054839,0.98780517424235,66.7655807572604,0.615165153796281,-1.40627679244792,1.15089268640259,-0.363367934669427},
 {0.526856245784157,8.53924016565782,0.983609884206856,64.0859859192596,0.609383787136405,-1.37195646991323,1.11605046506798,-0.352081081191174},
 {0.589076699676172,9.13056356873699,0.98607294694246,61.4876269328643,0.624867078978118,-1.4668386403904,1.21831479911006,-0.387910624701393},
 {0.556899103782851,9.06798259827753,0.985939043220172,59.2567294924018,0.615761034158294,-1.40974774901244,1.15485540253192,-0.365126550737192},
 {0.520146036403326,9.14611663203157,0.982322682151652,56.9144184327392,0.606113694174726,-1.35217051430655,1.09510101943987,-0.34525628972183},
 {0.55854997347197,9.44653952160664,0.987549889135793,54.8163266240497,0.614487663784062,-1.40121242169343,1.14421852955337,-0.361106008952542},
 {0.574035877303414,10.2259417446524,0.976115358018697,52.0875268058175,0.620768912779232,-1.44115352340995,1.19038910894524,-0.377782167544943},
 {0.589547275815385,10.6586680674179,0.974666615504447,49.9313405513593,0.624545648947466,-1.46552660722068,1.21941191684834,-0.389261139614291},
 {0.547809323713576,10.2254634190379,0.985701596695821,48.567943456866,0.609969776061149,-1.3748997008544,1.11960816608226,-0.354739113991889},
 {0.546731357558267,10.8956482682127,0.977698645009161,46.3102906116338,0.610560766112933,-1.37823693661842,1.12224433730155,-0.354618938777768},
 {0.550176019035903,11.0182404163128,0.982850375258373,44.6699219311406,0.609186376005361,-1.36880357628829,1.10955781304257,-0.349451526405941},
 {0.545964896402775,11.2587349600477,0.985233284155442,42.9911115457146,0.606559627569472,-1.35352356102496,1.09489573512692,-0.345564353889549},
 {0.534792458306961,11.6825244774819,0.984494985273397,41.2584069407349,0.601954288683573,-1.32301775296426,1.05402227883447,-0.327148065276026},
 {0.560439609435396,12.4581223240254,0.979917020018153,39.3944146582293,0.60944293393009,-1.37167578006024,1.11684262489563,-0.354410407592021},
 {0.575157671119813,13.5323754556504,0.971438536999274,37.4905714582984,0.613788343182609,-1.39772915472454,1.14387981584675,-0.3628465674744},
 {0.557228178937564,13.3744287663937,0.982243669872355,36.3560157058745,0.605054004522359,-1.3440703715949,1.08422881008745,-0.341909778674906},
 {0.591715457219329,15.2094773915404,0.965620831567028,34.3103263035001,0.616599212744505,-1.41678188918844,1.16983494932104,-0.374636930177004},
 {0.59624633714516,15.5499007604438,0.970157667869132,33.0441957799063,0.614126427641833,-1.39584361614111,1.13165565763592,-0.353811916262877},
 {0.59372327837328,16.2038125507137,0.97191786974622,31.7537611706057,0.611846539533023,-1.38581206588014,1.13167799206034,-0.359618448438843},
 {0.615313082437656,17.093953575405,0.970220474739471,30.3804157304956,0.615422942869717,-1.40430462533797,1.14273032361012,-0.35903558065353},
 {0.628385948507044,18.5158697824858,0.965027964538937,28.9875175752575,0.618807875587984,-1.43263428110825,1.19413097270216,-0.387383247332303},
 {0.634483589119393,20.798259833958,0.955929023798116,27.5538966926182,0.618906970141691,-1.43294367213805,1.19348579106041,-0.386311733777594},
 {0.62363663884647,19.4065618025186,0.977501535370479,26.9622165195002,0.609615737228927,-1.37304530155549,1.12063962297404,-0.357765059631903},
 {0.642374864792099,22.8904045699312,0.960901538532012,25.4397769713382,0.614207907468555,-1.40380709513825,1.16147028710899,-0.375340419460452},
 {0.623017337948341,22.1809224908493,0.978580224804494,24.7927070850403,0.601508908253046,-1.31729676384665,1.04182949644285,-0.321224792796124},
 {0.693794320447758,26.7206234891988,0.952301634643942,23.1623545308006,0.621307168411214,-1.44288895075352,1.19121821817626,-0.379279123746048},
 {0.685439492331694,26.6730242010282,0.964580206294068,22.4676098710767,0.614017469377625,-1.3996612875368,1.14924230485164,-0.367549103689711},
 {0.674716590327959,27.2379424068861,0.974969067480055,21.7389102479006,0.604120528111527,-1.33252668288862,1.05757695970477,-0.326588835459474},
 {0.763619829048352,37.4916071187182,0.932491036298545,19.9752032111028,0.627391359278064,-1.48751442944042,1.2578996356854,-0.411213319357678},
 {0.776943878663799,39.5173315162542,0.9348936038021,19.1754754110344,0.62436589040245,-1.46272524274664,1.21490594540718,-0.388436300338962},
 {0.802047298574645,41.9752392035332,0.934096795463993,18.3478347717054,0.624459872440725,-1.45863663454747,1.19769580265912,-0.376345545007151},
 {0.828950491435099,46.9315344435095,0.93003401721667,17.5074263746036,0.622938205988878,-1.44541873591234,1.17334832269352,-0.363174807524237},
 {0.886088348995724,52.3995679099585,0.922052200575652,16.6668288357846,0.631185977128448,-1.51203214013049,1.28612559061615,-0.421825067239836},
 {0.959593005579583,60.407718444525,0.909641189859478,15.7774816551733,0.638110880653965,-1.55695319402113,1.33663708876164,-0.439698045822256},
 {0.849473263544862,46.7780665892053,0.96459285107298,15.9608161710243,0.605977105390772,-1.34996767349148,1.09279582942027,-0.346745366107697},
 {0.927990048113306,55.8605453875333,0.946277444880498,15.0255102530048,0.614169841019088,-1.40247654823143,1.1572223850604,-0.372786300331709},
 {1.02745672402304,67.6554712541628,0.922167933429712,14.074086715238,0.621918328067141,-1.43188823228211,1.13942960498875,-0.343124215556992},
 {1.1588421602744,81.9594020156546,0.891302006365302,13.0822284172349,0.639941429824783,-1.55201512309807,1.28260626371686,-0.397250389239625},
 {1.02665334656311,63.6269113611158,0.945417759572223,13.226543474384,0.609190395397356,-1.35923795350723,1.07600699413582,-0.32838548807238},
 {1.18725050949154,81.2678438264235,0.905083664133549,12.1942782374574,0.62927601672494,-1.49335158664439,1.24630035605143,-0.398483601577989},
 {1.44645549625564,104.302192610788,0.857033513377897,11.2275007779997,0.658703202690562,-1.70428991422543,1.52942599880518,-0.520852226995724},
 {2.61271445924787,390.155595217011,0.868107062140321,10.0780088466844,0.554672839358666,-1.25536552001104,0.981172119040344,-0.293026294026781},
 {6.37020477003627,786.717445625155,0.779592406150283,8.72889317718905,0.521599469208091,-1.28978668130211,1.08021411015056,-0.343972641680869},
 {8.57965045204266,832.764580378138,0.795115540230369,8.28389152001558,0.436682082009271,-0.946101412106389,0.690372724046792,-0.192551285703409},
 {10,797.34527449202,0.704661647679632,7.63401078727442,0.415685819558618,-1.02142988466818,0.823379843707068,-0.250355490629891},
 {10,710.402777904542,0.718390706071279,7.40685517093479,0.348333745763901,-0.779377804196671,0.607031134954517,-0.190734628644481},
 {-0.433787510388776,0.001,0.786563344220556,6.27814666844078,0.28806874650637,-0.563935092991609,0.380419956333824,-0.103934750277677},
 {10,562.454029673778,0.654872020453966,7.24221569937114,0.276509787118157,-0.642298625461508,0.502648475087458,-0.157659994027173},
 {-0.497361938263332,0.00100000000000002,0.71222280022813,6.1959584223689,0.226547551726004,-0.46146431322422,0.313163767497801,-0.0852421273675269},
 {-0.580433778551644,0.001,0.621320351531281,6.4972101385708,0.219425613655758,-0.541968226322666,0.405162116944155,-0.109011129819806},
 {10,362.511576932928,0.635082343654445,7.69863341403317,0.179004689476817,-0.401844869638395,0.289510113673924,-0.0818461797332478},
 {-0.604693140410068,0.001,0.696935538710184,6.71709684925889,0.143976545180141,-0.284353877960836,0.178121238564532,-0.0435731344247832},
 {10,344.426795047116,0.595205862203231,8.99854476388242,0.143269942850943,-0.385464528656097,0.318823382348654,-0.0996906371955324},
 {10,261.173964998727,0.631821727221177,9.27506690979363,0.113371203231297,-0.26900030698897,0.19401949100404,-0.0524438402653393},
 {10,195.116938126466,0.671816700545435,9.53730402074855,0.0888279641113354,-0.186025515257938,0.117086309762985,-0.0273149253844159},
 {9.99999999999999,145.295125980518,0.715579799339886,9.81131848442083,0.0688181510948007,-0.127305528084967,0.069980066065924,-0.0140660654118421},
 {9.99999999999996,225.794906979098,0.612825751805682,9.70484410448955,0.0688589969543873,-0.176118964406482,0.0510366745111866,0.0821259242058927},
 {9.99999999995572,176.640184114113,0.660214359133412,10.2644278003732,0.0518007201396574,-0.115669522830214,0.0215215092527448,0.0518630763041102},
 {9.99999999999965,137.69084602797,0.717547514472868,11.300753841972,0.038280167619673,-0.0744391197950866,0.00662308652199913,0.0321080729549038},
 {10,106.256875609153,0.82011921185978,18.3839097786575,0.0277007318827253,-0.0467581730145154,-0.000161570731934282,0.0194373338561529},
 {9.99999999828793,84.2192159552589,0.894116038739576,24.7317891334842,0.0195482288671899,-0.0285220739966045,-0.00266443995052618,0.0114652052228533},
 {2.36639919685863,13.3053423593119,0.644333142273848,25.0595756412607,0.0164685373535058,-0.0268943389458819,-0.0162485869019698,-0.00788738863947879},
 {-4.53740269053977,108.613551080375,0.680764572777399,27.5222489974784,0.0107513721939836,-0.0143837887636383,-0.00994601606191355,-0.00543788559879785},
 {-4.22373492411192,82.5704967499006,0.723107385070936,29.4997735431822,0.00667544395597688,-0.00712695759390064,-0.0056920064948993,-0.00351033448713768},
 {-3.078838255265,72.568407343192,0.770504642558524,31.751356010908,0.00388436877538174,-0.00319275307180328,-0.00298998024977324,-0.00208470482852578},
 {-0.290449895560533,50.670930019125,0.824913473989947,34.4289328922493,0.00207096747311776,-0.00124471569063232,-0.00140366458872928,-0.00111048557194436},
 {3.11686628109559,240.151269491781,0.879851538929162,37.7700252814936,0.000974338191521473,-0.000395130164281211,-0.000564769554043955,-0.000510011615629482},
 {2.04978900892023,99.5031767148908,0.935289094739752,42.0193535169496,0.000376909904006494,-8.88511043890215e-05,-0.000180613838422112,-0.000188045788248098},
 {3.4103453736169,304.44918853864,0.655017803308544,50.2584158254203,-0,0,0,0},
 {3.75112299555678,203.156354934049,0.624070213236809,52.7840539734612,-0,0,0,0},
 {3.83415775072406,202.838222861612,0.616445891506776,53.382876716922,-0,0,0,0}
};
}



// ---- pitch_lookup.h ----

#include <array>
#include <cmath>
namespace spirebridge {
// Analytic frequency controls, generated off RT; no original table/audio stored.
// Native1e2ca0:float index scaling and -5.75 shift, double exp2 -> float ratio,
// then float A440 phase scale. Preserve rounding stages; no FMA/fast-math.
// 1280 positions per semitone; exact control comparisons at measured sample rates.
class PitchLookup {
 std::array<float,163840>increment{};float rate_=0;
 public:
 bool prepare(float rate=48000){if(!std::isfinite(rate)||rate<32000||rate>192000)return false;float scale=1802240.f/rate;for(int i=0;i<163840;i++){float exponent=float(i)*(1.f/15360.f);exponent=exponent-5.75f;float ratio=float(std::exp2(double(exponent)));increment[i]=ratio*scale;}rate_=rate;return true;}
 static bool index(float pitch,int&out){if(!std::isfinite(pitch)||pitch<0||pitch>=128)return false;int value=int(pitch*2560.f+.5f)>>1;if(value<0||value>=163840)return false;out=value;return true;}
 bool phaseIncrement(float pitch,float&out)const{int i;if(rate_==0||!index(pitch,i))return false;out=increment[i];return true;}
 float atIndex(int i)const{return i>=0&&i<163840&&rate_!=0?increment[i]:0;}
 float sampleRate()const{return rate_;}
};
}



// ---- classic_phase.h ----

#include <cmath>
namespace spirebridge {
struct ClassicPosition {int index=0;float fraction=0;};
// Native positive-frequency Classic reader phase, in4096-point table units.
// No runtime floor/pow/log. MIDI reset/free phase and phase modulation are external.
class ClassicPhase {
 float phase_=0,increment_=440.f*4096.f/48000.f;
 public:
 bool setIncrement(float value){if(!std::isfinite(value)||value<0||value>=2048)return false;increment_=value;return true;}
 bool resetRaw(float value){if(!std::isfinite(value)||value<0||value>=4096)return false;phase_=value;return true;}
 bool resetCycles(double cycles){if(!std::isfinite(cycles))return false;double p=cycles-std::floor(cycles);float raw=float(p*4096);if(raw>=4096)raw=0;phase_=raw;return true;}
 ClassicPosition position()const{int index=int(phase_);return {index&4095,phase_-float(index)};}
 void advance(){phase_+=increment_;if(phase_>=4096)phase_+=-4096;}
 float raw()const{return phase_;}
 const float* rawPointer()const{return &phase_;}
};
}


namespace spirebridge {
// Independent Fourier synthesis of Classic waves from a smooth spectral-response
// model. Tables are generated analytically off the audio thread, not recorded.
// The model approximates native harmonic shaping; native pitch/voice lifecycle
// and exact factory-table parity are separate, unfinished work.
class ClassicOscillator {
 static constexpr int N=4096,LEVELS=128;
 using Tables=std::array<std::array<float,N>,LEVELS>;
 static double logResponse(double x,const double*p){double z=p[3]*std::log(x/p[2]);return p[0]*x*x/(1+p[1]*x*x*x*x)-.5*(z>40?z:std::log1p(std::exp(z)));}
 static void inverse(std::array<std::complex<double>,N>&a){
  for(int i=1,j=0;i<N;i++){int bit=N>>1;for(;j&bit;bit>>=1)j^=bit;j^=bit;if(i<j)std::swap(a[i],a[j]);}
  for(int length=2;length<=N;length<<=1){double angle=2*std::acos(-1.)/length;std::complex<double> step(std::cos(angle),std::sin(angle));for(int base=0;base<N;base+=length){std::complex<double>w=1;for(int j=0;j<length/2;j++){auto u=a[base+j],v=a[base+j+length/2]*w;a[base+j]=u+v;a[base+j+length/2]=u-v;w*=step;}}}
 }
 static const Tables&tables(){static const Tables t=[](){Tables result{};std::array<std::complex<double>,N> spectrum{};double pi=std::acos(-1.);
  for(int level=0;level<LEVELS;level++){spectrum.fill(0);auto p=classic_response[level];double fundamental=440*std::pow(2.,(level-69)/12.)/22050,normal=logResponse(fundamental,p);
   for(int k=1;k<N/2;k++){double x=k*fundamental,response=std::exp(logResponse(x,p)-normal);if(response<1e-12)continue;double xx=x*x,phase=x*(p[4]+xx*(p[5]+xx*(p[6]+xx*p[7]))),amplitude=N*response/(pi*k);std::complex<double> c(-std::sin(phase)*amplitude,std::cos(phase)*amplitude);spectrum[k]=c;spectrum[N-k]=std::conj(c);}
   inverse(spectrum);for(int i=0;i<N;i++)result[level][i]=float(spectrum[i].real()/N);
  }return result;}();return t;}
 const Tables&bank;ClassicPhase phase;float morph_=0,scale_=classicFundamentalScale(440.);int offset_=2048,level_=69;
 float wave(ClassicPosition position,int offset)const{int i=(position.index+offset)&(N-1);float fraction=position.fraction;float a=bank[level_][i],b=bank[level_][(i+1)&(N-1)];
  // Native factory data stores the final wrap slope with this sign.
  float delta=i==N-1?a-b:b-a;return a+delta*fraction;}
 public:
 ClassicOscillator():bank(tables()){}
 void setFrequency(double hz,double sampleRate=48000){scale_=classicFundamentalScale(hz);double increment=(std::isfinite(hz)&&std::isfinite(sampleRate)&&sampleRate>0)?std::clamp(hz/sampleRate,0.,.499):0;phase.setIncrement(float(increment*N));level_=std::isfinite(hz)&&hz>0?int(std::clamp(float(69+12*std::log2(hz/440)),0.f,127.f)):0;}
 // Audio-rate pitch path: no pow/log, table creation or allocation.
 bool setPitch(float pitch,const PitchLookup&lookup){float value;if(!lookup.phaseIncrement(pitch,value))return false;if(!phase.setIncrement(value))return false;level_=int(pitch);scale_=classicFundamentalScaleAtBand(level_);return true;}
 void setShape(float morph,float width){morph_=std::isfinite(morph)?std::clamp(morph,0.f,1.f):0;offset_=std::isfinite(width)?int(std::floor(std::clamp(width,0.f,1.f)*N))&(N-1):N/2;}
 void setPhase(double p){if(!phase.resetCycles(p))phase.resetRaw(0);}
 bool setPhaseRaw(float raw){return phase.resetRaw(raw);}
 float phaseRaw()const{return phase.raw();}
 const float* phasePointer()const{return phase.rawPointer();}
 float process(){auto position=phase.position();float v=wave(position,0)-morph_*wave(position,offset_);phase.advance();return v*scale_;}
};
}



// ---- unison.h ----

#include <array>
#include <cmath>
#include <algorithm>
namespace spirebridge {
// Independent unison control model, inferred from per-voice native measurements.
// Stored gains are relative to one centered voice. Native channel weights also
// include the measured 0.5 scale; use outputLeft/outputRight at the audio boundary.
// No audio or note render is stored.
struct UnisonVoice {float semitones=0,left=0,right=0;};
struct UnisonLayout {
 int count=0;std::array<UnisonVoice,9> voices{};
 float outputLeft(int j)const{return j>=0&&j<count?voices[j].left*.5f:0.f;}
 float outputRight(int j)const{return j>=0&&j<count?voices[j].right*.5f:0.f;}
 inline static constexpr float detune17[17]={1.56897826e-08f,0.0967268429f,0.220362963f,0.339636368f,0.467635551f,0.591273293f,0.71490894f,0.838544858f,0.967272879f,1.21526994f,1.47127064f,1.93454989f,2.43418031f,2.93381439f,3.43345017f,3.92800005f,9.99999994f};
 inline static constexpr float density_anchors[9][4][9]={{{0.0f,0,0,0,0,0,0,0,0},{0.0f,0,0,0,0,0,0,0,0},{0.0f,0,0,0,0,0,0,0,0},{0.0f,0,0,0,0,0,0,0,0}},{{-0.2f,0.3f,0,0,0,0,0,0,0},{-0.049f,0.05f,0,0,0,0,0,0,0},{-0.4f,0.4f,0,0,0,0,0,0,0},{-0.034f,0.034f,0,0,0,0,0,0,0}},{{-0.2f,0.0f,0.3f,0,0,0,0,0,0},{-0.062f,0.001f,0.064f,0,0,0,0,0,0},{-0.4f,0.0f,0.4f,0,0,0,0,0,0},{-0.034f,0.0f,0.034f,0,0,0,0,0,0}},{{-0.11f,-0.2f,0.3f,0.15f,0,0,0,0,0},{-0.074f,-0.024f,0.026f,0.076f,0,0,0,0,0},{-0.3f,-0.4f,0.4f,0.3f,0,0,0,0,0},{-0.112f,-0.034f,0.034f,0.105f,0,0,0,0,0}},{{-0.11f,-0.2f,0.0f,0.25f,0.15f,0,0,0,0},{-0.086f,-0.042f,0.002f,0.046f,0.091f,0,0,0,0},{-0.3f,-0.4f,0.0f,0.4f,0.3f,0,0,0,0},{-0.112f,-0.034f,0.0f,0.034f,0.105f,0,0,0,0}},{{-0.08f,-0.11f,-0.2f,0.24f,0.15f,0.1f,0,0,0},{-0.098f,-0.058f,-0.017f,0.024f,0.064f,0.105f,0,0,0},{-0.2f,-0.3f,-0.4f,0.4f,0.3f,0.2f,0,0,0},{-0.223f,-0.112f,-0.034f,0.034f,0.105f,0.202f,0,0,0}},{{-0.08f,-0.11f,-0.2f,0.0f,0.23f,0.15f,0.1f,0,0},{-0.112f,-0.074f,-0.036f,0.001f,0.038f,0.076f,0.113f,0,0},{-0.2f,-0.3f,-0.4f,0.0f,0.4f,0.3f,0.2f,0,0},{-0.223f,-0.112f,-0.034f,0.0f,0.034f,0.105f,0.202f,0,0}},{{-0.05f,-0.08f,-0.11f,-0.2f,0.22f,0.15f,0.1f,0.05f,0},{-0.125f,-0.089f,-0.053f,-0.018f,0.018f,0.054f,0.09f,0.125f,0},{-0.1f,-0.2f,-0.3f,-0.4f,0.4f,0.3f,0.2f,0.1f,0},{-0.362f,-0.223f,-0.112f,-0.034f,0.034f,0.105f,0.202f,0.348f,0}},{{-0.05f,-0.08f,-0.11f,-0.2f,0.0f,0.21f,0.15f,0.1f,0.05f},{-0.137f,-0.103f,-0.069f,-0.034f,0.0f,0.035f,0.069f,0.103f,0.138f},{-0.1f,-0.2f,-0.3f,-0.4f,0.0f,0.4f,0.3f,0.2f,0.1f},{-0.362f,-0.223f,-0.112f,-0.034f,0.0f,0.034f,0.105f,0.202f,0.348f}}};
 inline static constexpr float gains[9][9]={{1.0f,0,0,0,0,0,0,0,0},{0.67f,0.67f,0,0,0,0,0,0,0},{0.58f,0.406f,0.58f,0,0,0,0,0,0},{0.49f,0.49f,0.49f,0.49f,0,0,0,0,0},{0.45f,0.45f,0.225f,0.45f,0.45f,0,0,0,0},{0.42f,0.42f,0.42f,0.42f,0.42f,0.42f,0,0,0},{0.395f,0.395f,0.395f,0.1975f,0.395f,0.395f,0.395f,0,0},{0.38f,0.38f,0.38f,0.38f,0.38f,0.38f,0.38f,0.38f,0},{0.36f,0.36f,0.36f,0.36f,0.18f,0.36f,0.36f,0.36f,0.36f}};
 inline static constexpr float pans[9][9]={{0.0f,0,0,0,0,0,0,0,0},{-1.0f,1.0f,0,0,0,0,0,0,0},{-1.0f,0.0f,1.0f,0,0,0,0,0,0},{1.0f,-0.5f,0.5f,-1.0f,0,0,0,0,0},{1.0f,-0.5f,0.0f,0.5f,-1.0f,0,0,0,0},{-1.0f,0.66f,-0.33f,0.33f,-0.66f,1.0f,0,0,0},{-1.0f,0.66f,-0.33f,0.0f,0.33f,-0.66f,1.0f,0,0},{1.0f,-0.75f,0.5f,-0.25f,0.25f,-0.5f,0.75f,-1.0f,0},{1.0f,-0.75f,0.5f,-0.25f,0.0f,0.25f,-0.5f,0.75f,-1.0f}};
 // Derive intervals from triads, seventh chords, ninths and perfect ratios.
 struct ChordSet {
  float interval[9][18][9]{};
  ChordSet(){
   for(int n=1;n<=9;n++)for(int m=1;m<18;m++)for(int j=0;j<n;j++){
    float v=0;
    if(m<3){int split=m==1 || n<5?n/2:(n+1)/3; v=n==1||j<split?0:m==1?12:(j>=(n==7?4:n-split) || n<5?24:12);}
    else if(m==3||m==4||m==14||m==15){
     const int triad[]={0,m==3?4:m==4?3:m==14?2:5,7};
     v=12*(j/3)+triad[j%3];
    }else if(m<9||m==12||m==13){
     const int seventh[]={0,m>=12?6:(m>=7?3:4),m>=12?3:7,m==13?9:(m==5||m==7?11:10)};
     v=12*(j/4)+seventh[j%4];
    }else if(m<=11){
     const int third=m==9?3:4, seventh=m==10?11:10;
     const int open[]={0,14,7,third,seventh,19,seventh+12,third+12,26};
     const int dominant[]={0,seventh,14,third,7,third+12,19,seventh+12,26};
     v=m==11?dominant[j]:open[j];
    }else v=(j%2?12*std::log2(m==16?1.5:4./3.):0)+12*(j/2-(j>=6?5:0));
    interval[n-1][m][j]=v;
   }
  }
  const auto& operator[](int i)const{return interval[i];}
 };
 inline static const ChordSet chords{};
 bool configure(int n,float detune,float density,float width,int octaveMode=0){
  count=0;voices={};if(n<1||n>9||octaveMode<0||octaveMode>17||!std::isfinite(detune)||!std::isfinite(density)||!std::isfinite(width))return false;
  detune=std::clamp(detune,0.f,1.f);density=std::clamp(density,0.f,1.f);width=std::clamp(width,0.f,1.f);
  float p=detune*16;int i=std::min(15,int(p));float spread=detune17[i]+(detune17[i+1]-detune17[i])*(p-i);
  int a=density<=.5f?0:(density<=.75f?1:2);float t=a==0?density*2:(a==1?(density-.5f)*4:(density-.75f)*4);
  for(int j=0;j<n;j++){float d=density_anchors[n-1][a][j]+(density_anchors[n-1][a+1][j]-density_anchors[n-1][a][j])*t;float g=gains[n-1][j],pan=pans[n-1][j]*width;
   voices[j]={d*spread+float(chords[n-1][octaveMode][j]),g*(1-pan),g*(1+pan)};
  }count=n;return true;
 }
};
}



// ---- phase_start_policy.h ----

#include <algorithm>
namespace spirebridge {
// OSC phase knob -> native start policy (Spire 1.5.10 x86_64, common OSC 0x344470).
// Measured: knob<.03f -> mode0/base0; .03f<=knob<.06f -> mode2 base .0001; else min(1.137*knob-.06,1)
// (work/general/phase_mode_fields). Mode2 start of unison voice j: (j+1)*(4095*base)/count,
// exact against phase_policy_trace.jsonl. Mode0: single voice in mono keeps running (native 0x63);
// multi-unison in mono draws each voice j in order from the oscillator's PhasePool (phase_pool.h).
// polyManyVoices = voice mode poly (cfg+0x200>=4) with polyphony !=1 (cfg+0x210): every unison voice
// draws from the pool, even count1. Poly with polyphony1 behaves like mono (work/general/phase_poly).
// Triggered voices draw in voice-index order inside one callback (native wrapper 0x339100 order).
// Ana>=.502512574f (measured, work/general/phase_mode_fields/ana_threshold_fine.jsonl) selects native mode1:
// mono / polyphony1 -> free run (0x63 override); poly many voices -> Coherent (PhasePool::coherent).
// Native cfg+0x1e0 is the final raw NoteOn clock interval for the callback, owned by the global MIDI processor.
// VoiceEngine derives it from owner-supplied monotonic seconds; native samples the system clock twice.
// FM/HardFM reader helpers implement mode1 as free run; those source groups apply that exception.
enum class PhaseStartMode {Fixed,FreeRun,Pool,Coherent};
// Matrix: the start uses the scalar-matrix value of the Phase destination (raw target 8 for OSC1,
// curve 0, clamped0..1) evaluated for the trigger block; the zero/free-run override also tests the
// MODULATED value, while the native mode comes from the knob only (work/general/phase_matrix).
struct PhaseKnob {PhaseStartMode mode;float base;int nativeMode;};
inline PhaseStartMode resolvePhaseStart(int nativeMode,float modulated,int unisonCount,bool polyManyVoices){
 if(!polyManyVoices&&modulated==0&&(nativeMode!=0||unisonCount<=1))return PhaseStartMode::FreeRun; // native 0x63
 return nativeMode==2?PhaseStartMode::Fixed:nativeMode==1?PhaseStartMode::Coherent:PhaseStartMode::Pool;}
inline PhaseKnob mapPhaseKnob(float knob,int unisonCount,bool polyManyVoices,float analog=0){
 int nativeMode;float base;
 if(!(knob>=.03f)){nativeMode=analog>=.502512574f?1:0;base=0;} // native mode0/1, base0
 else if(knob<.06f){nativeMode=2;base=.0001f;}
 else {float scaled=knob*1.137f;base=std::min(scaled-.06f,1.f);nativeMode=2;} // separate mul/sub: no FMA (native mulss, subss)
 return {resolvePhaseStart(nativeMode,base,unisonCount,polyManyVoices),base,nativeMode};}
// Raw start in4096 units; valid only for PhaseStartMode::Fixed. Float order as native mulss/divss.
inline float fixedPhaseStart(float base,int voice,int unisonCount){float scaled=base*4095.f;float numerator=float(voice+1)*scaled;return numerator/float(unisonCount);}
}



// ---- phase_pool.h ----

#include <cmath>
#include <cstdint>
namespace spirebridge {
// Native OSC phase-mode-0 start pool (Spire 1.5.10, 0x34d0be..0x34da58). One instance per
// oscillator, shared by all its voices. Draw without replacement from18 entries; when empty,
// refill alternately from table B then A. RNG: b^=a; a'=b+a (int32 wrap), seed 0x67452301/0xEFCDAB89,
// scale 2^-31. Tables and seed measured identical for OSC1-4, all voices, runs and chunks
// (work/general/phase_pool). Their generator is not recovered; values are measured constants.
class PhasePool {
 static constexpr int N=18;
 static constexpr float tableA[N]={4084,3694,1063,1164,2624,1240,1650,3870,1459,2661,2434,879,3265,1428,1203,2795,2690,4065};
 static constexpr float tableB[N]={1759,3681,3217,713,598,715,1967,4010,3535,2296,157,2075,2086,1524,3929,231,1088,82};
 static constexpr float initialReference[9]={82,1088,1759,1524,3535,4010,598,713,2075};
 float pool_[N]{};const float*reference_[9]{};int remaining_=0;bool toggle_=false;int32_t r60_=0x67452301,r70_=int32_t(0xEFCDAB89u);
 static int32_t wrapAdd(int32_t a,int32_t b){return int32_t(uint32_t(a)+uint32_t(b));}
 public:
 void reset(){for(auto&r:reference_)r=nullptr;remaining_=0;toggle_=false;r60_=0x67452301;r70_=int32_t(0xEFCDAB89u);}
 // Returns raw start in4096 units. No allocation; O(N).
 float draw(){
  if(remaining_==0){const float*src=toggle_?tableA:tableB;for(int i=0;i<N;i++)pool_[i]=src[i];toggle_=!toggle_;remaining_=N;}
  int32_t a=r70_,b=r60_^a;r60_=b;r70_=wrapAdd(b,a);
  float x=std::fabs(float(a)*4.65661287e-10f);float scaled=float(remaining_)*x;int index=int(scaled);
  float v=pool_[index];for(int i=index;i<remaining_-1;i++)pool_[i]=pool_[i+1];remaining_--;return v;}
 // Native mode1 (0x34d1c0..0x34e280): elapsed>1.5 -> draw; else wrap(.01*draw + phase of unison slot j
 // of the oscillator's last accepted source-role reset, read now). Initial references point to
 // nine constructor seed values from a separate initialization pool (node+dd0), not the live RNG.
 float coherent(int j,float elapsed){float d=draw();if(elapsed>1.5f||j<0||j>=9)return d;float v=d*.01f;v=v+(reference_[j]?*reference_[j]:initialReference[j]);if(v>=4096)v+=-4096;return v;}
 // Every accepted trigger (including free-run mode99) stores the triggered slot as the shared reference (0x34de74).
 void setReference(int j,const float*phase){if(j>=0&&j<9)reference_[j]=phase;}
 bool hasReference(int j)const{return j>=0&&j<9&&reference_[j];}
 int remaining()const{return remaining_;}
};
}


namespace spirebridge {
// Common Classic oscillator group. Construct on the control thread to prepare shared tables.
// This node has no envelope/filter/effects. startPhase applies the measured NoteOn phase policy;
// unison index j follows native slot order voice+0x19a0+j*0x680.
class ClassicGroup {
 std::array<ClassicOscillator,9> oscillators;
 UnisonLayout layout;int octave_=0;
 public:
 bool configure(double baseHz,float morph,float pulseWidth,int count,float detune,float density,float stereoWidth,int octaveMode=0,double sampleRate=48000){
  if(!std::isfinite(baseHz)||!std::isfinite(sampleRate)||!std::isfinite(morph)||!std::isfinite(pulseWidth)||baseHz<=0||sampleRate<=0){layout=UnisonLayout{};return false;}
  UnisonLayout candidate;if(!candidate.configure(count,detune,density,stereoWidth,octaveMode)){layout=UnisonLayout{};return false;}
  std::array<double,9> frequencies{};
  for(int j=0;j<count;j++){frequencies[j]=baseHz*std::pow(2.,candidate.voices[j].semitones/12.);if(frequencies[j]>=sampleRate*.49){layout=UnisonLayout{};return false;}}
  layout=candidate;octave_=octaveMode;for(int j=0;j<count;j++){oscillators[j].setFrequency(frequencies[j],sampleRate);oscillators[j].setShape(morph,pulseWidth);}return true;
 }
 bool setPitch(float pitch,const PitchLookup&lookup){int indices[9];for(int j=0;j<layout.count;j++)if(!PitchLookup::index(pitch+layout.voices[j].semitones,indices[j]))return false;if(lookup.sampleRate()==0)return false;for(int j=0;j<layout.count;j++)if(!oscillators[j].setPitch(pitch+layout.voices[j].semitones,lookup))return false;return true;}
 void resetPhase(double cycles){for(auto&o:oscillators)o.setPhase(cycles);}
 // Native NoteOn start (phase_start_policy.h). pool is the oscillator's shared PhasePool.
 // Coherent mode reads the last reset voice's live phase: to match native callback order the owner
 // applies each voice's NoteOn immediately before rendering that voice's block, voices in index order.
 // modulated: optional scalar-matrix value of the Phase destination (evaluateModulationScalar with
 // base k.base); nullptr means no routes. Native first trigger after a route change lags (not modelled).
 void startPhase(float knob,bool polyManyVoices,PhasePool&pool,float analog=0,float elapsedSeconds=0,const float*modulated=nullptr){auto k=mapPhaseKnob(knob,layout.count,polyManyVoices,analog);
  if(modulated&&std::isfinite(*modulated)&&*modulated>=0&&*modulated<=1){k.base=*modulated;k.mode=resolvePhaseStart(k.nativeMode,k.base,layout.count,polyManyVoices);}
  if(k.mode==PhaseStartMode::FreeRun)return;
  for(int j=0;j<layout.count;j++){float raw=k.mode==PhaseStartMode::Fixed?fixedPhaseStart(k.base,j,layout.count):k.mode==PhaseStartMode::Pool?pool.draw():pool.coherent(j,elapsedSeconds);
   oscillators[j].setPhaseRaw(raw);pool.setReference(j,oscillators[j].phasePointer());}}
 // Per-block unison detune/density/width (native scalar matrix in 0x344470: 0x34499c/0x34495d/0x34451c);
 // keeps count and octave mode, frequencies follow setPitch. Invalid values keep the old layout.
 bool setUnison(float detune,float density,float width){UnisonLayout candidate;if(!candidate.configure(layout.count,detune,density,width,octave_))return false;layout=candidate;return true;}
 // Per-sample smoothed CtrlA/CtrlB (native smoothers node+0x140/+0x1e0) for every unison voice.
 void setShape(float morph,float pulseWidth){for(int j=0;j<layout.count;j++)oscillators[j].setShape(morph,pulseWidth);}
 float phaseRaw(int j)const{return j>=0&&j<9?oscillators[j].phaseRaw():0;}
 void render(float* stereo,int frames){if(!stereo||frames<=0)return;for(int k=0;k<frames;k++){float l=0,r=0;for(int j=0;j<layout.count;j++){float v=oscillators[j].process();l+=v*layout.outputLeft(j);r+=v*layout.outputRight(j);}stereo[2*k]=l;stereo[2*k+1]=r;}}
 const UnisonLayout& configuration()const{return layout;}
};
}



// ---- classic_selected.h ----

// ---- selected_wave.h ----

#if defined(__SSE2__)
#include <emmintrin.h>
#endif

// ---- harmonic_wave.h ----

// ---- wave_harmonic_recipes.h ----
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
namespace spirebridge {
// SINTEZ additive bank. Centers in harmonic units, phase slope in eighths of a turn.
// Center zero denotes a power-law rolloff. Models are prepared before rendering.
struct SintezPalette {
 struct Resonance { double center, width, slope, amplitude, phase; };
 float data[49][128][2]{};
 const auto& operator[](int i)const{return data[i];}
 SintezPalette(){
  constexpr double pi=3.141592653589793;
  static constexpr Resonance modes[]={
  {0, 2.5, -4, 0.89469, -3.12544},
  {3, 0.65, 0, 0.36481, -0.03814},
  {5, 0.65, 0, 0.17194, 3.13484},
  {7, 0.65, 0, 0.0835, -0.00169},
  {2, 0.65, 2, 0.047269, -2.99777},
  {9, 0.65, 0, 0.051234, -3.1415},
  {6, 0.65, -4, 0.037539, -0.00501},
  {4, 0.65, -4, 0.031261, 2.99983},
  {11, 0.65, 0, 0.032552, -0.00033},
  {13, 0.65, 0, 0.023745, -3.14133},
  {15, 0.65, 0, 0.016369, -0.00032},
  {17, 0.65, 0, 0.01099, -3.14146},
  {10, 0.65, -4, 0.0086041, 0.00569},
  {22, 3.2, -2, 0.0046889, -1.61757},
  {22, 3.2, 2, 0.004692, 1.61872},
  {8, 0.65, -4, 0.0053427, 3.11809},
  {19, 0.65, 0, 0.0049478, -0.00154},
  {33, 4.2, -2, 0.0017749, -1.53766},
  {33, 4.2, 2, 0.0017745, 1.53804},
  {14, 0.65, -4, 0.003474, 0.0066},
  {18, 0.65, -4, 0.0023823, 0.00577},
  {47, 4.2, 2, 0.00095592, 1.56814},
  {47, 4.2, -2, 0.00095589, -1.5682},
  {23, 0.65, -4, 0.0021511, 0.00454},
  {12, 0.65, -4, 0.0010062, 3.10832},
  {61, 4.2, -2, 0.00058099, -1.57043},
  {61, 4.2, 2, 0.000581, 1.57042},
  {29, 0.65, -4, 0.0016322, 0.00146},
  {16, 0.65, -4, 0.00074738, 3.12105},
  {76, 4.2, 2, 0.00039475, 1.57085},
  {76, 4.2, -2, 0.00039475, -1.57086},
  {21, 1.35, 0, 0.00056215, 3.13515},
  {27, 0.65, -4, 0.00081841, 3.13274},
  {40, 1.8, 2, 0.000626, 1.62973},
  {40, 1.8, -2, 0.0006261, -1.62969},
  {91, 4.2, 2, 0.00030483, 1.57079},
  {91, 4.2, -2, 0.00030483, -1.57079},
  {106, 4.2, -2, 0.00021936, -1.5708},
  {106, 4.2, 2, 0.00021936, 1.5708},
  {34, 1.8, -4, 0.00020485, 0.01112},
  {26, 1.35, 0, 0.00027238, 0.00517},
  {54, 1.8, -2, 0.00031782, -1.57744},
  {54, 1.8, 2, 0.00031777, 1.57756},
  {120, 4.2, 2, 0.00017128, 1.57063},
  {120, 4.2, -2, 0.00017128, -1.57063},
  {21, 1.35, -4, 0.00034456, 3.12521},
  {69, 1.8, 2, 0.00025081, 1.57055},
  {69, 1.8, -2, 0.0002508, -1.57047},
  {31, 0.65, -4, 0.00055584, 3.13573},
  {39, 1.8, -4, 0.00016294, 0.01126},
  {0, 2.0, 0, 0.62893, -1.5694},
  {9, 3.2, 0, 0.00061964, 1.4268},
  {20, 3.2, 0, 0.00071576, 1.5646},
  {33, 4.2, 0, 0.00047492, 1.62208},
  {3, 1.35, 0, 0.0004031, 0.63184},
  {47, 4.2, 0, 0.00032867, 1.64443},
  {14, 1.35, 0, 0.00032166, 1.46925},
  {26, 1.35, 0, 0.00030087, 1.57571},
  {61, 4.2, 0, 0.00021658, 1.6476},
  {5, 1.35, -1, 0.00015476, -0.60183},
  {76, 4.2, 0, 0.00014238, 1.66088},
  {40, 1.8, 0, 0.00020433, 1.65274},
  {3, 1.35, -4, 5.0626e-05, -0.2581},
  {19, 3.2, -1, 8.493e-05, 1.64365},
  {91, 4.2, 0, 9.8957e-05, 1.67542},
  {20, 3.2, 1, 7.3716e-05, 1.47521},
  {29, 1.35, 0, 0.00017602, 1.57357},
  {106, 4.2, 0, 7.524e-05, 1.69102},
  {12, 0.65, 0, 9.2939e-05, 1.71635},
  {5, 0.65, -4, 6.772e-05, 2.63404},
  {0, 2.0, 0, 0.68304, -0.9463},
  {2, 0.65, -3, 0.041076, 2.32589},
  {4, 1.35, 0, 0.042368, -2.27093},
  {4, 0.65, -4, 0.032644, 1.03932},
  {10, 3.2, 0, 0.004006, -2.86096},
  {5, 0.65, -4, 0.029844, -2.24184},
  {7, 0.65, 1, 0.0061926, -2.75231},
  {20, 3.2, 0, 0.0016262, 3.11785},
  {8, 0.65, -1, 0.00060486, -1.57497},
  {33, 4.2, 0, 0.00067607, 2.99239},
  {9, 0.65, 3, 0.00066979, 1.57644},
  {14, 3.2, 1, 0.0003737, -2.89916},
  {47, 4.2, 0, 0.00044032, 2.83823},
  {6, 0.65, -2, 0.014137, -2.20552},
  {26, 1.35, 0, 0.000521, 3.09135},
  {16, 3.2, -1, 0.00021074, -3.09233},
  {61, 4.2, 0, 0.00030588, 2.69344},
  {11, 0.65, 3, 0.00023678, -0.32719},
  {75, 4.2, 0, 0.00020443, 2.56348},
  {14, 3.2, 2, 9.8543e-05, 1.01778},
  {29, 1.35, 0, 0.00032079, 3.10508},
  {40, 1.8, 0, 0.00025144, 2.90245},
  {90, 4.2, 0, 0.00014414, 2.48502},
  {21, 1.35, 1, 0.0001998, 2.18828},
  {13, 3.2, -2, 7.0817e-05, 0.03103},
  {0, 2.0, -1, 0.8187, 0.35834},
  {3, 1.35, 0, 0.11276, -0.35674},
  {6, 1.35, 0, 0.053355, -1.63017},
  {3, 1.35, 3, 0.016581, 1.56644},
  {6, 1.35, 2, 0.009424, -2.81921},
  {14, 3.2, 0, 0.0076973, -1.84578},
  {4, 0.65, -3, 0.011323, -1.03642},
  {11, 3.2, -1, 0.005482, -2.65722},
  {10, 1.35, 1, 0.0060391, -3.03293},
  {22, 3.2, -1, 0.0023405, -2.98267},
  {6, 1.35, -3, 0.0024903, 2.94132},
  {26, 3.2, 0, 0.0022066, -1.8152},
  {15, 3.2, 1, 0.0017105, 1.67539},
  {10, 0.65, -4, 0.0018696, 1.21436},
  {31, 3.2, -1, 0.0010676, -2.55033},
  {38, 4.2, 0, 0.0008876, -1.9262},
  {12, 0.65, 3, 0.0014462, 1.63072},
  {18, 0.65, 0, 0.0017677, 0.44023},
  {45, 4.2, -1, 0.00055759, -2.71319},
  {23, 3.2, 1, 0.00052022, -0.00299},
  {53, 4.2, 0, 0.00043583, -2.0934},
  {8, 0.65, -3, 0.00066646, -1.27736},
  {14, 0.65, -4, 0.00064946, 1.77206},
  {23, 3.2, -2, 0.00034281, -0.7354},
  {17, 1.35, 3, 0.00043674, -1.39457},
  {30, 3.2, 1, 0.00034639, -1.84297},
  {62, 4.2, -1, 0.00034831, -2.8085},
  {69, 4.2, 0, 0.00027202, -2.35683},
  {45, 1.8, 0, 0.00035655, -2.64709},
  {20, 3.2, -3, 0.00013679, 1.4002},
  {79, 4.2, -1, 0.00018336, -2.84648},
  {85, 4.2, 0, 0.0001781, -2.58221},
  {33, 4.2, -2, 0.00010825, 0.85398},
  {37, 4.2, 1, 0.00014869, 2.17291},
  {60, 1.8, 0, 0.00024133, -2.79254},
  {96, 4.2, -1, 0.00012844, -2.82234},
  {39, 1.8, -1, 0.00026142, -3.11783},
  {102, 4.2, 0, 0.00011494, -2.7794},
  {0, 1.5, 0, 0.45923, -1.56466},
  {2, 0.65, -4, 0.033824, -1.54692},
  {3, 0.65, 0, 0.021585, -1.58573},
  {10, 3.2, 0, 0.0049412, 1.57778},
  {20, 3.2, 0, 0.002919, 1.58923},
  {4, 0.65, 3, 0.0034147, -1.67073},
  {33, 4.2, 0, 0.0019807, 1.57528},
  {6, 1.35, 0, 0.0023517, 1.55875},
  {48, 4.2, 0, 0.0013469, 1.58559},
  {15, 1.35, 0, 0.0015016, 1.5363},
  {63, 4.2, 0, 0.00095972, 1.59281},
  {26, 1.35, 0, 0.0015917, 1.57221},
  {78, 4.2, 0, 0.00072993, 1.58758},
  {5, 0.65, -3, 0.00079453, -0.47305},
  {94, 4.2, 0, 0.0005729, 1.57895},
  {41, 1.8, 0, 0.00094333, 1.58526},
  {110, 4.2, 0, 0.00045165, 1.59341},
  {56, 1.8, 0, 0.0006849, 1.58977},
  {125, 4.2, 0, 0.00037528, 1.59342},
  {29, 0.65, 0, 0.00067138, 1.6681},
  {17, 0.65, 0, 0.00049711, 1.42938},
  {70, 1.8, 0, 0.0004397, 1.59987},
  {86, 1.8, 0, 0.00052502, 1.65628},
  {23, 0.65, 0, 0.00047449, 1.41003},
  {10, 3.2, -2, 0.00015015, 2.18689},
  {10, 3.2, 2, 0.00011882, 1.25988},
  {102, 1.8, 0, 0.00034002, 1.59812},
  {36, 4.2, -1, 0.00014355, -0.29997},
  {36, 4.2, 1, 0.00013742, -2.8823},
  {18, 0.65, -2, 0.00039405, -1.59581},
  {26, 3.2, -2, 0.00013643, 1.37848},
  {26, 1.35, 2, 0.00018628, 1.70133},
  {50, 4.2, 1, 0.00010318, -1.90897},
  {50, 4.2, -1, 0.00010289, -1.19933},
  {13, 1.35, 2, 0.0001526, -0.85053},
  {20, 3.2, -3, 9.6875e-05, 2.80314},
  {29, 1.35, -4, 0.00012734, 1.50356},
  {73, 0.75, 0, 0.0002456, 1.60897},
  {10, 3.2, -3, 5.0297e-05, 0.36307},
  {20, 1.35, 3, 8.4445e-05, 0.91141},
  {89, 4.2, 1, 8.5693e-05, 0.10063},
  {85, 4.2, -1, 8.7112e-05, -2.9956},
  {117, 1.8, 0, 0.00022415, 1.59328},
  {62, 4.2, -1, 5.8361e-05, -2.04686},
  {62, 4.2, 1, 5.7945e-05, -1.0554},
  {13, 0.65, -2, 0.00013777, -1.51605},
  {0, 1.0, 0, 0.60404, 0.03959},
  {2, 0.65, -4, 0.14048, -1.74965},
  {10, 3.2, 0, 0.078889, -3.13499},
  {7, 3.2, 1, 0.032152, -1.88829},
  {20, 3.2, 0, 0.031826, -3.14063},
  {3, 0.65, 3, 0.039785, -2.0213},
  {33, 4.2, 0, 0.02045, -3.10501},
  {48, 4.2, 0, 0.013489, -3.11168},
  {11, 3.2, -1, 0.0078702, 1.83199},
  {13, 3.2, 1, 0.0098501, 2.53856},
  {63, 4.2, 0, 0.010644, -3.12597},
  {26, 1.35, 0, 0.015173, -3.07127},
  {79, 4.2, 0, 0.0088642, -3.08199},
  {96, 4.2, 0, 0.0072667, -3.09491},
  {15, 1.35, -1, 0.01275, -2.5601},
  {113, 4.2, 0, 0.0058274, -3.11784},
  {41, 1.8, 0, 0.0096882, -3.09373},
  {125, 4.2, 0, 0.0048357, -3.1004},
  {5, 1.35, 3, 0.0032425, -2.44707},
  {55, 1.8, 0, 0.0065478, -3.07097},
  {71, 1.8, 0, 0.0076746, -3.03329},
  {15, 3.2, -2, 0.0033371, -0.04022},
  {29, 0.65, 0, 0.0065287, -3.09606},
  {87, 1.8, 0, 0.0053591, -3.05019},
  {105, 1.8, 0, 0.0056613, -3.08907},
  {23, 1.35, -1, 0.002986, 3.0133},
  {4, 0.65, -1, 0.0027305, -1.24672},
  {25, 3.2, 2, 0.0014381, -2.59296},
  {36, 4.2, 1, 0.0014244, -1.32109},
  {36, 4.2, -1, 0.0014756, 1.38917},
  {11, 3.2, 2, 0.0010523, 0.62938},
  {28, 0.65, -3, 0.0022863, -0.2349},
  {58, 0.75, 0, 0.0042373, -3.00607},
  {17, 1.35, 3, 0.0011221, -1.8223},
  {91, 0.75, 0, 0.0026759, 3.07376},
  {74, 4.2, 1, 0.0013686, 1.06412},
  {70, 4.2, -1, 0.0011183, -0.53283},
  {44, 0.75, 0, 0.0021933, -3.03193},
  {101, 0.75, 0, 0.001937, 3.06141},
  {9, 1.35, -4, 0.00071312, 1.2599},
  {18, 3.2, -3, 0.00063144, -1.44081},
  {21, 1.35, 2, 0.0011167, -0.77985},
  {26, 0.65, -3, 0.001342, -2.03645},
  {62, 4.2, 1, 0.00058536, 0.31887},
  {83, 4.2, -1, 0.0006804, -0.2016},
  {109, 4.2, 1, 0.00079752, -0.74991},
  {108, 4.2, -1, 0.00065378, 0.9812},
  {30, 0.65, 3, 0.0011341, 1.81018},
  {89, 0.75, 1, 0.0019704, 2.2901},
  {119, 1.8, 0, 0.0011909, -2.91473},
  {51, 4.2, -1, 0.00055668, 0.16107},
  {48, 4.2, 1, 0.0004733, -0.21044},
  {95, 4.2, 1, 0.00047878, -0.06556},
  {35, 4.2, -2, 0.00022301, 1.34986},
  {58, 0.75, -4, 0.00085468, 0.0804},
  {96, 1.8, -1, 0.00072168, 0.34618},
  {83, 1.8, 1, 0.00076381, -0.04657},
  {35, 4.2, 2, 0.00022341, -1.10526},
  {90, 0.75, -4, 0.00093121, 2.87907},
  {58, 4.2, -2, 0.00041252, -2.95672},
  {57, 4.2, 2, 0.00032616, -3.05571},
  {6, 1.35, -2, 0.00030097, -1.25274},
  {103, 1.8, 2, 0.00041597, -0.96991},
  {12, 1.35, -4, 0.00024692, -1.56217},
  {128, 0.75, 0, 0.00095298, -3.10517},
  {32, 0.65, -4, 0.00066908, 0.07307},
  {76, 0.75, 0, 0.0013738, 1.31121},
  {22, 1.35, -3, 0.00030262, 1.92842},
  {103, 1.8, -2, 0.0004735, 0.92125},
  {44, 0.75, -4, 0.00060867, 0.12149},
  {92, 4.2, -2, 0.00026871, -2.41245},
  {117, 4.2, 1, 0.00030579, 2.90141},
  {75, 4.2, -2, 0.00018337, -1.67324},
  {109, 4.2, 2, 0.00017189, -2.42236},
  {64, 1.8, -1, 0.00028885, -0.60358},
  {107, 1.8, -2, 0.00024217, 2.60305},
  {46, 0.75, 3, 0.00027664, 1.48053},
  {122, 0.75, 0, 0.00043174, 2.43473},
  {41, 0.75, -4, 0.00018768, -3.02405},
  {76, 1.8, 3, 0.00016033, 1.31189},
  {102, 1.8, -4, 0.00017072, 3.00256},
  {87, 0.75, -4, 0.00024924, -1.58429},
  {55, 0.75, 3, 0.00025813, 2.53263},
  {117, 4.2, 2, 0.00011792, 1.55002},
  {34, 0.75, -4, 0.00022257, -2.99466},
  {49, 4.2, -2, 8.9914e-05, 0.34454},
  {70, 1.8, 2, 0.00013038, 2.577},
  {2, 0.65, 3, 0.49701, 2.92752},
  {1, 0.65, -1, 0.31315, 0.29498},
  {3, 0.65, -1, 0.072729, -1.40563},
  {4, 0.65, 1, 0.063877, 2.31422},
  {6, 1.35, -4, 0.017149, 0.62424},
  {8, 0.65, 3, 0.0045727, -2.108},
  {7, 0.65, 0, 0.0035232, 0.52626},
  {11, 1.35, 3, 0.0025744, -0.55948},
  {5, 0.65, -1, 0.013879, 1.04966},
  {11, 1.35, 0, 0.00084578, -1.65252},
  {13, 0.65, -3, 0.00069534, 0.39598},
  {20, 0.65, -2, 0.00046435, -1.40452},
  {16, 0.65, 1, 0.00038802, -1.34649},
  {9, 0.65, -2, 0.0012691, -2.73128},
  {14, 0.65, 1, 0.00019777, 1.2432},
  {21, 1.35, -4, 0.0002153, 0.35569},
  {18, 0.65, 1, 0.00014201, 3.08762},
  {27, 3.2, -4, 7.576e-05, -2.38352},
  {24, 1.35, -1, 0.00011031, -1.14126},
  {15, 0.65, -3, 6.7784e-05, 0.43035},
  {29, 1.35, -1, 9.028e-05, -2.97498},
  {23, 1.35, 1, 7.1728e-05, -2.93969},
  {11, 1.35, -2, 0.00033544, 0.18062},
  {2, 1.35, 0, 0.41933, 0.03353},
  {2, 1.35, -3, 0.093401, -2.03687},
  {4, 0.65, -1, 0.075018, 0.3831},
  {1, 3.2, 3, 0.018172, -2.76051},
  {5, 0.65, 2, 0.01525, -2.41998},
  {7, 0.65, 1, 0.0046442, -0.42835},
  {6, 0.65, -2, 0.0032135, 1.17198},
  {12, 3.2, 0, 0.00051641, -1.25582},
  {8, 0.65, -4, 0.00093818, 0.5021},
  {10, 0.65, 2, 0.00053792, 1.89474},
  {2, 1.35, 0, 0.39239, 0.14102},
  {1, 3.2, 2, 0.05388, 1.05674},
  {4, 0.65, 0, 0.085402, -0.86663},
  {8, 1.35, 0, 0.023445, 0.19322},
  {4, 1.35, -3, 0.015423, -0.55976},
  {5, 1.35, 3, 0.012174, 0.03716},
  {11, 1.35, 1, 0.009494, 1.75584},
  {8, 1.35, 3, 0.0065296, -1.10272},
  {6, 1.35, -2, 0.0059843, -3.03436},
  {10, 1.35, -3, 0.0047181, -0.78042},
  {17, 1.35, 2, 0.0020899, -0.1792},
  {12, 0.65, -4, 0.0033702, -1.49803},
  {15, 3.2, -1, 0.0006649, 1.00782},
  {21, 3.2, 0, 0.00070816, -1.40589},
  {17, 3.2, -2, 0.00053868, -0.08034},
  {9, 0.65, 0, 0.0089138, -0.53582},
  {23, 3.2, 3, 0.00042354, -1.96951},
  {15, 1.35, -4, 0.00049919, 1.61424},
  {24, 0.65, -1, 0.00050649, 2.79497},
  {30, 3.2, 0, 0.00017677, -2.08362},
  {19, 0.65, -3, 0.00028209, 0.57996},
  {21, 1.35, 2, 0.00019019, -0.19694},
  {83, 1.8, -1, 0.00020517, 3.01081},
  {32, 3.2, -4, 9.6852e-05, -2.89821},
  {28, 3.2, -1, 0.00010054, 0.83328},
  {93, 4.2, 0, 0.00011348, -0.77935},
  {54, 0.75, -1, 0.00023463, 1.19068},
  {43, 4.2, 0, 8.5787e-05, -1.48393},
  {69, 1.8, -3, 0.0001401, -0.55035},
  {13, 0.65, 1, 0.00076875, 2.11068},
  {59, 0.75, -1, 0.00018365, 3.07367},
  {36, 1.8, -2, 9.2273e-05, -0.31791},
  {30, 3.2, 3, 7.4454e-05, 0.3589},
  {108, 0.75, -1, 0.00014967, 2.25152},
  {68, 4.2, -1, 6.0095e-05, -1.66645},
  {3, 0.65, -4, 0.19979, -0.573},
  {4, 0.65, 0, 0.19411, 1.46505},
  {10, 0.65, -3, 0.21199, -2.4028},
  {2, 0.65, -2, 0.083866, -2.33882},
  {7, 0.65, 1, 0.11415, -0.63895},
  {7, 1.35, -3, 0.059244, -2.29202},
  {22, 0.65, -2, 0.10654, 2.4107},
  {9, 0.65, 1, 0.059786, -2.5304},
  {1, 0.65, 2, 0.0282, 2.31826},
  {12, 1.35, -2, 0.050411, 1.42971},
  {27, 3.2, 1, 0.026066, -2.92739},
  {5, 0.65, 3, 0.030554, 2.70908},
  {12, 1.35, 3, 0.027744, 2.3941},
  {26, 3.2, 2, 0.028014, -2.38107},
  {14, 1.35, -1, 0.024406, 1.2759},
  {23, 3.2, 3, 0.017189, 0.36779},
  {26, 3.2, -1, 0.011003, 0.61249},
  {17, 0.65, -2, 0.024804, 1.31997},
  {16, 3.2, 2, 0.0076052, 1.06599},
  {26, 3.2, -3, 0.0070757, -0.25759},
  {40, 1.8, 1, 0.013961, -0.05356},
  {21, 3.2, 1, 0.006804, 2.11618},
  {39, 1.8, -4, 0.015195, -1.2258},
  {12, 1.35, 1, 0.0090427, 0.36376},
  {47, 0.75, -1, 0.016339, -2.37364},
  {30, 1.35, 1, 0.017245, -2.20737},
  {50, 0.75, 3, 0.013473, 1.04323},
  {25, 3.2, -4, 0.0052617, 0.98438},
  {7, 1.35, -1, 0.0053202, 1.15697},
  {41, 0.75, -3, 0.010023, 1.75177},
  {49, 0.75, 0, 0.0081313, 2.6053},
  {34, 1.8, -1, 0.0042414, -2.8473},
  {32, 1.35, 3, 0.0041052, 0.9042},
  {36, 0.75, 2, 0.0057077, 1.41508},
  {61, 0.75, -1, 0.0059695, 0.83021},
  {30, 1.35, -2, 0.0029569, 1.96938},
  {16, 0.65, -1, 0.0068805, -2.26197},
  {69, 0.75, -4, 0.0055406, -1.80358},
  {46, 0.75, -3, 0.0054479, -2.28481},
  {20, 1.35, -1, 0.0025669, 2.15653},
  {44, 1.8, 2, 0.0027412, 0.99989},
  {38, 1.8, -2, 0.0027135, -1.6884},
  {63, 0.75, 1, 0.0032224, -1.56882},
  {55, 1.8, -2, 0.0021591, 0.48236},
  {51, 0.75, 1, 0.0039145, 3.10965},
  {29, 1.35, 3, 0.0034188, 2.26335},
  {75, 0.75, -1, 0.0022645, -0.30154},
  {38, 4.2, 0, 0.0010787, -0.81533},
  {67, 0.75, -1, 0.0021145, -2.86198},
  {44, 0.75, -1, 0.0018069, 0.74221},
  {18, 1.35, 3, 0.0015206, 0.66942},
  {79, 0.75, -2, 0.0020142, 1.88045},
  {73, 0.75, -4, 0.0017846, -1.74197},
  {59, 0.75, 0, 0.0018553, 0.69933},
  {41, 1.8, 3, 0.0015718, -2.56141},
  {64, 0.75, -3, 0.0013002, 2.17619},
  {87, 0.75, 2, 0.0013303, 0.30988},
  {79, 1.8, 1, 0.0009555, 1.82221},
  {101, 0.75, 0, 0.0011692, 2.14901},
  {53, 0.75, 1, 0.0011218, -0.99573},
  {24, 3.2, 0, 0.00099698, 0.73379},
  {57, 0.75, 1, 0.0009437, 2.65337},
  {34, 1.8, -2, 0.0010615, 1.25193},
  {60, 0.75, -4, 0.00065067, -0.85008},
  {48, 0.75, 3, 0.00095982, 1.04619},
  {54, 4.2, -3, 0.00042805, -2.46394},
  {65, 0.75, 1, 0.00069833, -1.48987},
  {81, 1.8, 3, 0.0004893, -1.26521},
  {125, 0.75, 2, 0.00056811, -1.94035},
  {34, 0.75, 2, 0.0006389, -1.55921},
  {89, 0.75, 0, 0.00047185, -1.41548},
  {70, 0.75, -1, 0.00042864, 2.93382},
  {82, 0.75, -2, 0.00055106, -2.06089},
  {77, 0.75, -4, 0.00044566, 3.00926},
  {93, 0.75, -3, 0.0004675, -2.88121},
  {102, 4.2, 3, 0.00016476, -2.71058},
  {68, 0.75, 2, 0.00039263, 2.13917},
  {73, 1.8, 1, 0.00026302, -1.95837},
  {85, 1.8, -1, 0.00020768, -0.5014},
  {89, 1.8, -4, 0.00017387, -2.69458},
  {126, 0.75, -2, 0.00027534, 1.15616},
  {62, 0.75, -4, 0.00020767, -2.42777},
  {98, 4.2, -4, 8.875e-05, -1.32977},
  {110, 4.2, -2, 7.213e-05, -1.49942},
  {85, 0.75, 3, 0.00020568, 0.53936},
  {71, 0.75, -4, 0.00020902, -1.62888},
  {93, 4.2, 2, 8.3541e-05, 1.76959},
  {66, 0.75, -4, 0.00017643, 2.88763},
  {55, 4.2, 3, 9.2186e-05, 2.5369},
  {122, 1.8, -2, 8.996e-05, -1.79053},
  {105, 1.8, 1, 9.2459e-05, 0.4826},
  {95, 4.2, 0, 6.3665e-05, -2.51143},
  {79, 4.2, 2, 9.3984e-05, -0.18784},
  {3, 0.65, -2, 0.36098, -1.99056},
  {1, 1.35, 0, 0.13432, 0.40996},
  {5, 0.65, -3, 0.1919, -1.60547},
  {10, 1.35, 3, 0.059544, 2.45873},
  {4, 0.65, 2, 0.079846, 2.20461},
  {15, 0.65, 0, 0.11062, 0.20238},
  {7, 1.35, -1, 0.060085, -2.35367},
  {11, 3.2, -3, 0.04668, -0.34028},
  {16, 0.65, 3, 0.048525, -2.75003},
  {12, 0.65, 1, 0.097134, -2.16472},
  {21, 3.2, 3, 0.015934, -0.63219},
  {1, 1.35, -4, 0.011388, 0.39834},
  {19, 1.35, -1, 0.02423, -1.5103},
  {8, 0.65, 1, 0.079318, 0.56389},
  {13, 0.65, 0, 0.064064, -1.91626},
  {19, 1.35, 1, 0.016538, -2.8351},
  {25, 3.2, 1, 0.0096431, -0.27753},
  {32, 3.2, 3, 0.012426, -2.63997},
  {25, 0.65, -2, 0.015929, -2.33002},
  {30, 0.65, 0, 0.01612, 2.68169},
  {19, 3.2, -3, 0.0052222, 0.99849},
  {34, 1.8, 2, 0.0087218, 2.32455},
  {10, 0.65, 0, 0.038985, -1.9558},
  {40, 1.8, -1, 0.0067818, 0.72931},
  {42, 1.8, 1, 0.0046046, 2.72583},
  {22, 0.65, -2, 0.0052627, 0.11237},
  {27, 0.65, -2, 0.0040365, -0.387},
  {6, 0.65, 2, 0.047831, -1.71447},
  {35, 1.8, -1, 0.0027911, -0.42932},
  {49, 1.8, 3, 0.0029547, 0.69933},
  {45, 4.2, -3, 0.0015195, -0.93793},
  {29, 0.65, 3, 0.0036927, 1.64851},
  {37, 0.75, 1, 0.0028495, 2.32448},
  {40, 0.75, 3, 0.0026334, 1.07123},
  {25, 3.2, 2, 0.00092811, 0.4128},
  {62, 1.8, -3, 0.0012551, 0.21134},
  {50, 4.2, 2, 0.00080495, -1.60768},
  {58, 0.75, -3, 0.001925, -1.0879},
  {61, 1.8, 2, 0.00088748, -2.85316},
  {32, 0.65, 0, 0.0016008, -3.00635},
  {53, 1.8, -4, 0.00070684, 0.45393},
  {42, 4.2, 0, 0.00081937, 0.85881},
  {24, 0.65, -3, 0.0014771, -0.80839},
  {14, 0.65, -4, 0.052415, 1.03018},
  {50, 1.8, -2, 0.00071292, 0.00311},
  {57, 0.75, 1, 0.00092601, 0.80506},
  {47, 0.75, 0, 0.0011089, -2.61094},
  {66, 4.2, 3, 0.00032352, -0.84652},
  {38, 4.2, -4, 0.00043777, -0.6548},
  {63, 0.75, -1, 0.00069151, 2.54891},
  {50, 1.8, 0, 0.00037658, -0.02431},
  {69, 0.75, -1, 0.00059677, 2.25127},
  {34, 1.8, -3, 0.00029487, 0.80967},
  {77, 0.75, -1, 0.00044861, 1.72358},
  {45, 0.75, 3, 0.00046375, -1.5453},
  {57, 4.2, -1, 0.00020538, -1.35666},
  {72, 0.75, -4, 0.00032738, 0.63494},
  {77, 1.8, 3, 0.00018382, -0.56434},
  {66, 1.8, -2, 0.00024354, 2.21392},
  {17, 0.65, 0, 0.0033472, 0.31143},
  {41, 4.2, -2, 0.00014957, -0.46006},
  {67, 1.8, 2, 0.00019018, -1.67035},
  {71, 0.75, 0, 0.0002505, 0.8728},
  {75, 0.75, -3, 0.00019591, -0.26402},
  {39, 1.8, -3, 0.00019344, -2.93777},
  {2, 0.65, -2, 0.41412, 0.97657},
  {0, 1.0, 2, 0.21164, 1.57417},
  {4, 0.65, 0, 0.21161, 0.90662},
  {4, 1.35, -4, 0.10908, -0.7272},
  {10, 0.65, -4, 0.18457, 1.01606},
  {7, 0.65, -3, 0.10431, 2.9456},
  {12, 0.65, -3, 0.11982, 2.72085},
  {5, 0.65, 0, 0.058996, 2.07568},
  {12, 3.2, 0, 0.018636, 2.42794},
  {14, 1.35, 3, 0.026295, 0.87947},
  {22, 3.2, 2, 0.016699, -1.49293},
  {9, 1.35, -2, 0.022792, -1.29691},
  {34, 4.2, 2, 0.0070972, -1.68354},
  {19, 0.65, -3, 0.01121, -1.30374},
  {12, 3.2, 1, 0.0046842, -0.7402},
  {15, 1.35, -2, 0.0067895, 2.28079},
  {49, 4.2, 2, 0.0047399, -1.5787},
  {20, 3.2, 3, 0.0040909, -2.19707},
  {21, 3.2, 0, 0.0037288, -2.49547},
  {65, 4.2, 2, 0.0037136, -1.55859},
  {26, 1.35, -1, 0.0035148, -3.12438},
  {81, 4.2, 2, 0.0029677, -1.57846},
  {7, 1.35, 1, 0.0042988, -2.58237},
  {98, 4.2, 2, 0.0025321, -1.55825},
  {29, 1.35, 3, 0.0042082, 0.76716},
  {115, 4.2, 2, 0.0020051, -1.56674},
  {17, 0.65, -1, 0.0041786, 0.05719},
  {42, 1.8, 2, 0.0033376, -1.48073},
  {32, 1.35, -4, 0.0027711, -0.85922},
  {24, 1.35, -3, 0.0020864, -2.64015},
  {57, 1.8, 2, 0.0032225, -1.56106},
  {127, 4.2, 2, 0.0016995, -1.56769},
  {73, 1.8, 2, 0.0024112, -1.5821},
  {89, 1.8, 2, 0.0017553, -1.51933},
  {25, 3.2, 1, 0.0010881, 0.77494},
  {35, 4.2, 1, 0.00099086, -2.27788},
  {107, 1.8, 2, 0.0019086, -1.57913},
  {21, 1.35, -2, 0.00091324, -2.15029},
  {38, 4.2, 3, 0.00052583, -0.02904},
  {32, 3.2, -2, 0.00084113, -2.99349},
  {28, 0.65, 0, 0.0020725, -0.59912},
  {53, 4.2, 1, 0.00038291, 2.54752},
  {59, 4.2, 3, 0.00043356, 0.89991},
  {34, 4.2, -3, 0.00056541, 0.84888},
  {93, 0.75, 2, 0.0010457, -1.71384},
  {7, 1.35, 3, 0.00063657, 2.1598},
  {67, 4.2, 1, 0.00026931, 2.73398},
  {77, 4.2, 3, 0.00036778, 0.76971},
  {37, 0.75, -1, 0.0011053, 2.91881},
  {103, 0.75, 2, 0.00075196, -1.50504},
  {81, 4.2, 1, 0.00019648, 2.53937},
  {50, 4.2, 3, 0.00020097, 0.40643},
  {16, 0.65, 2, 0.00060654, -2.69772},
  {111, 4.2, 3, 0.0002241, -0.85522},
  {110, 4.2, 1, 0.00024929, -2.31283},
  {33, 4.2, -1, 0.00024358, 0.01589},
  {121, 1.8, 2, 0.00042217, -1.57238},
  {91, 0.75, 3, 0.00061716, 2.25852},
  {25, 1.35, 3, 0.00033035, -2.19168},
  {60, 1.8, 1, 0.00037162, 1.88352},
  {86, 0.75, 2, 0.0004928, -1.52722},
  {68, 1.8, 3, 0.0002374, 0.14928},
  {45, 0.75, 2, 0.00052414, -1.7304},
  {98, 0.75, 2, 0.00045723, 1.69062},
  {39, 0.75, -3, 0.00029294, -1.34684},
  {75, 1.8, 1, 0.00031735, 1.81955},
  {92, 0.75, -2, 0.00024758, -1.88767},
  {105, 1.8, -4, 0.000173, -2.63699},
  {105, 4.2, 0, 0.00010269, 0.02594},
  {75, 1.8, -4, 0.00014534, -0.01754},
  {44, 1.8, -2, 0.00010433, -2.98043},
  {55, 4.2, 0, 7.6827e-05, 2.40138},
  {95, 1.8, 0, 0.00016063, 2.61294},
  {32, 3.2, 0, 9.1923e-05, 2.48424},
  {80, 1.8, -4, 0.00011548, -2.09003},
  {1, 0.65, 2, 0.66508, -2.00703},
  {4, 0.65, -3, 0.11593, -1.7531},
  {4, 1.35, 2, 0.099292, -1.13298},
  {2, 0.65, -1, 0.066568, 2.42778},
  {7, 0.65, 2, 0.028823, 2.88684},
  {5, 0.65, -1, 0.088156, 0.85672},
  {8, 0.65, -3, 0.0149, -1.96555},
  {6, 0.65, -3, 0.041676, 0.81665},
  {13, 0.65, -4, 0.007369, -0.42203},
  {11, 0.65, -1, 0.005158, 0.64886},
  {14, 1.35, -1, 0.0029786, -1.05173},
  {10, 0.65, 2, 0.0035878, 0.27371},
  {13, 1.35, 2, 0.0023479, 2.3432},
  {9, 0.65, 0, 0.0025175, -1.50117},
  {18, 3.2, 0, 0.00076459, 0.04689},
  {15, 0.65, -4, 0.00095237, -0.62961},
  {19, 1.35, 2, 0.00037224, 2.98836},
  {27, 3.2, 0, 0.00022079, -0.54327},
  {1, 0.65, -2, 0.62987, 2.12587},
  {6, 0.65, 3, 0.13413, -1.59239},
  {2, 0.65, 1, 0.061574, 2.59041},
  {8, 1.35, 2, 0.036777, 0.97777},
  {4, 0.65, 1, 0.036622, 1.60336},
  {5, 1.35, -2, 0.020364, 2.64439},
  {12, 3.2, -3, 0.013627, -0.95164},
  {17, 0.65, -3, 0.030951, 0.54781},
  {15, 3.2, -1, 0.010164, 0.35631},
  {9, 1.35, -1, 0.0084949, -2.05213},
  {17, 1.35, 1, 0.014615, 2.46651},
  {13, 1.35, 3, 0.012694, -0.53579},
  {20, 0.65, -3, 0.012382, -2.11382},
  {10, 1.35, 3, 0.0066305, 2.77735},
  {24, 1.35, 3, 0.0068295, 0.48889},
  {30, 0.65, -3, 0.0096105, 1.03874},
  {11, 0.65, -1, 0.0050275, -0.89275},
  {30, 1.35, 1, 0.0070189, 2.90616},
  {14, 1.35, 1, 0.002837, -0.52776},
  {26, 0.65, -3, 0.0054941, -1.19808},
  {21, 0.65, 3, 0.003941, 1.67623},
  {34, 0.75, -3, 0.0051552, 0.80896},
  {4, 1.35, -4, 0.001664, -1.78137},
  {28, 0.65, -2, 0.0038186, -0.09384},
  {37, 0.75, 3, 0.0041887, 0.61087},
  {40, 1.8, -1, 0.0019803, 2.30336},
  {32, 0.65, 1, 0.0040737, -0.97181},
  {25, 3.2, 0, 0.0015535, 2.38502},
  {7, 0.65, -1, 0.0069547, -2.51122},
  {42, 0.75, 3, 0.0029382, -0.28636},
  {23, 1.35, -3, 0.0015837, -0.90826},
  {48, 0.75, 3, 0.0022091, 0.40508},
  {55, 1.8, 3, 0.0013468, 0.59961},
  {36, 0.75, -2, 0.0025088, 0.1847},
  {46, 1.8, -2, 0.00092156, -2.25238},
  {44, 0.75, 2, 0.0016851, -0.06999},
  {24, 3.2, 1, 0.00056312, -0.23976},
  {52, 1.8, -3, 0.00085695, 1.97891},
  {18, 0.65, -3, 0.0050888, -2.228},
  {38, 4.2, 1, 0.00066288, 0.03845},
  {47, 4.2, 0, 0.00042143, -1.45203},
  {75, 1.8, 3, 0.00070794, -0.30554},
  {40, 4.2, -2, 0.00062029, 2.99797},
  {60, 1.8, -2, 0.00041913, -2.83755},
  {74, 1.8, -2, 0.00037028, 1.63254},
  {39, 0.75, 3, 0.00059129, -1.05049},
  {49, 0.75, -3, 0.00071801, 0.17461},
  {63, 1.8, 2, 0.0003445, -1.18376},
  {31, 3.2, 3, 0.00031993, 2.23682},
  {69, 0.75, -1, 0.00048332, -2.21864},
  {64, 1.8, -2, 0.00034883, -0.91234},
  {57, 1.8, -4, 0.00041078, 2.48061},
  {55, 1.8, 1, 0.00024736, 1.08851},
  {73, 1.8, 1, 0.0003183, 1.39082},
  {103, 1.8, -4, 0.00029079, 0.00997},
  {46, 0.75, 2, 0.0004566, -0.28487},
  {113, 1.8, -3, 0.00028008, 2.22588},
  {107, 0.75, -2, 0.00050413, -3.08336},
  {83, 1.8, -4, 0.00027498, -0.07709},
  {110, 1.8, 2, 0.00027956, -3.071},
  {123, 1.8, -4, 0.00025634, -0.98094},
  {124, 4.2, -1, 0.00016024, 1.5093},
  {87, 0.75, -4, 0.00034674, 1.15269},
  {110, 0.75, -2, 0.00042566, -1.05576},
  {101, 4.2, -1, 0.0001562, -2.47461},
  {119, 0.75, 2, 0.00030889, 2.00069},
  {72, 1.8, -4, 0.00022593, 2.48521},
  {77, 0.75, 0, 0.00032967, 1.2805},
  {52, 1.8, -1, 0.00020582, -2.67462},
  {95, 1.8, -3, 0.00019546, 1.2835},
  {100, 1.8, 3, 0.00019227, 2.33697},
  {19, 0.65, 1, 0.001318, 3.06525},
  {81, 1.8, 1, 0.00016381, 0.18145},
  {63, 4.2, -4, 0.00011419, 0.65022},
  {67, 1.8, 2, 0.00015273, -2.55263},
  {126, 0.75, 2, 0.00020361, 0.66477},
  {51, 1.8, 2, 0.00013192, -2.45467},
  {85, 0.75, -1, 0.00017579, -2.14553},
  {89, 1.8, 2, 0.00011929, 0.47727},
  {95, 0.75, 2, 0.00017258, 2.98879},
  {34, 1.8, 2, 0.00019122, -0.811},
  {116, 0.75, -2, 0.00016276, -1.13542},
  {105, 0.75, 1, 0.00016103, 1.06256},
  {3, 0.65, -4, 0.28634, 2.94173},
  {0, 1.0, 3, 0.12512, -1.0477},
  {6, 0.65, -3, 0.1287, 1.63551},
  {7, 1.35, 2, 0.076457, -1.46299},
  {9, 1.35, -4, 0.047051, 0.08944},
  {6, 1.35, 0, 0.03906, 0.02608},
  {18, 0.65, -2, 0.072147, 3.12221},
  {2, 0.65, -1, 0.020417, -2.64004},
  {15, 1.35, -2, 0.040775, -0.7408},
  {20, 1.35, 2, 0.038746, 0.75461},
  {12, 3.2, 0, 0.014589, -1.51443},
  {12, 1.35, -2, 0.021025, 3.02917},
  {14, 1.35, 2, 0.01998, 1.95612},
  {24, 1.35, 0, 0.021509, 0.45784},
  {24, 1.35, -4, 0.011929, -2.61186},
  {15, 3.2, -4, 0.005186, 1.3086},
  {33, 4.2, 3, 0.0042704, 2.26443},
  {4, 0.65, -4, 0.0072672, -0.45562},
  {20, 0.65, -1, 0.010589, 0.86802},
  {9, 1.35, -2, 0.0050653, -0.95465},
  {27, 0.65, 3, 0.011138, 2.92841},
  {16, 1.35, 1, 0.0060396, -0.85712},
  {47, 4.2, 3, 0.0027887, 2.11035},
  {64, 4.2, 3, 0.0025122, 2.05123},
  {11, 1.35, 2, 0.0028965, -1.31214},
  {36, 4.2, -4, 0.0017981, 2.4132},
  {80, 4.2, 3, 0.001859, 1.97913},
  {30, 3.2, 1, 0.0016253, -0.38573},
  {22, 0.65, -3, 0.0029469, -0.17943},
  {96, 4.2, 3, 0.0015798, 2.01515},
  {33, 4.2, -1, 0.0012115, 2.70754},
  {114, 4.2, 3, 0.0011113, 2.0444},
  {55, 1.8, 3, 0.0023705, 2.27922},
  {28, 1.35, -3, 0.0021077, 0.38953},
  {42, 1.8, 3, 0.0016673, 1.62118},
  {126, 4.2, 3, 0.00093796, 2.04404},
  {72, 1.8, 3, 0.001706, 2.29881},
  {32, 3.2, 0, 0.00061435, 0.51893},
  {105, 1.8, 3, 0.0011923, 2.11798},
  {41, 1.8, 0, 0.0007313, -2.62939},
  {51, 0.75, 0, 0.0009222, -2.37607},
  {60, 4.2, -4, 0.00057434, -0.93088},
  {37, 0.75, 1, 0.0011007, -2.12994},
  {36, 4.2, -2, 0.00037915, 1.23087},
  {88, 1.8, 3, 0.001033, 2.18753},
  {50, 4.2, 2, 0.00053474, -2.28246},
  {55, 4.2, -2, 0.00056811, 0.7159},
  {30, 1.35, 3, 0.0010219, -0.60536},
  {42, 4.2, -3, 0.00049259, -1.66477},
  {18, 1.35, -4, 0.001713, -0.43747},
  {55, 0.75, 0, 0.0010997, -1.9546},
  {27, 1.35, -1, 0.00062548, 2.78198},
  {69, 4.2, 2, 0.00037723, -0.66993},
  {65, 0.75, -1, 0.00065263, -2.24207},
  {53, 1.8, -3, 0.00049061, 0.92497},
  {76, 4.2, -4, 0.00030513, -0.57278},
  {109, 0.75, 3, 0.00072529, 2.22133},
  {61, 1.8, 0, 0.00035366, 1.93277},
  {102, 1.8, -1, 0.00032711, 2.80077},
  {49, 4.2, -1, 0.0003719, 0.0618},
  {94, 1.8, 0, 0.00031705, -0.74506},
  {84, 4.2, 2, 0.00023484, -0.52637},
  {86, 1.8, -2, 0.00025728, 0.07813},
  {33, 1.8, -3, 0.00032652, 1.41375},
  {42, 1.8, -2, 0.00045178, -0.33358},
  {72, 4.2, 1, 0.00016038, -1.0238},
  {115, 0.75, -1, 0.00036737, 0.65376},
  {121, 1.8, 3, 0.00041483, 2.32246},
  {70, 1.8, -3, 0.0002117, -0.40239},
  {19, 3.2, 3, 0.00030863, -1.17609},
  {91, 4.2, -4, 0.00018093, -0.57703},
  {49, 1.8, -4, 0.00026505, -1.10335},
  {80, 0.75, -1, 0.00037984, -2.73351},
  {98, 4.2, 2, 0.00013892, -0.55315},
  {100, 1.8, -3, 0.00020149, 0.7548},
  {58, 0.75, 3, 0.00047263, 2.2983},
  {111, 0.75, -3, 0.00028887, -2.31732},
  {119, 0.75, 0, 0.00026002, -2.11568},
  {90, 4.2, -1, 0.00011706, 1.32827},
  {125, 0.75, -1, 0.00025201, -1.22271},
  {46, 1.8, 1, 0.00011905, -2.04207},
  {108, 1.8, 0, 0.00016782, -2.53827},
  {47, 1.8, -2, 0.00024702, 2.64277},
  {128, 0.75, 1, 0.00027059, 2.24153},
  {60, 4.2, 1, 0.00012878, 2.20507},
  {82, 1.8, -4, 0.00017595, 1.67885},
  {86, 4.2, 1, 6.962e-05, -1.38657},
  {67, 0.75, -3, 0.00018764, 1.41803},
  {71, 1.8, 0, 0.00010806, 3.03824},
  {105, 0.75, 0, 0.00017154, 1.86431},
  {122, 0.75, -2, 0.00015222, 2.84313},
  {40, 1.8, 1, 0.00018262, 2.25293},
  {97, 4.2, 1, 5.5115e-05, 0.06839},
  {2, 0.65, 2, 0.38351, 1.94911},
  {4, 0.65, -4, 0.38715, 1.25347},
  {4, 3.2, 0, 0.090949, 0.7184},
  {10, 0.65, -4, 0.14118, -0.76951},
  {7, 1.35, -3, 0.061838, -1.09867},
  {6, 1.35, 2, 0.049659, -1.78001},
  {0, 1.5, -2, 0.036868, 2.32672},
  {14, 3.2, 0, 0.031675, -1.01366},
  {13, 1.35, 3, 0.0325, -2.17866},
  {6, 1.35, -1, 0.019113, 1.7519},
  {11, 3.2, 1, 0.0089091, -0.95898},
  {13, 1.35, -2, 0.0090746, 1.39541},
  {20, 1.35, 2, 0.016124, 1.68384},
  {20, 3.2, -3, 0.0062664, 0.61443},
  {9, 1.35, -1, 0.010447, -0.2249},
  {16, 1.35, 2, 0.007642, -1.12248},
  {26, 1.35, 2, 0.0085414, -0.91346},
  {17, 1.35, -1, 0.0079243, 3.04996},
  {23, 1.35, -1, 0.0041616, 1.01998},
  {8, 0.65, 2, 0.0073698, 0.27966},
  {36, 0.75, -1, 0.0049857, 2.72495},
  {31, 3.2, 3, 0.0021133, 0.4262},
  {15, 1.35, -3, 0.0035689, -0.00591},
  {19, 0.65, 0, 0.0053476, -2.69105},
  {27, 1.35, -3, 0.0022732, 2.3987},
  {20, 3.2, -4, 0.00096555, 1.41943},
  {31, 1.35, 0, 0.0012267, -2.25162},
  {23, 1.35, 1, 0.0016184, 1.20025},
  {42, 1.8, -3, 0.0014274, 0.79712},
  {40, 1.8, 1, 0.00092901, 1.06589},
  {35, 1.8, 3, 0.0016794, -1.29413},
  {30, 1.35, -3, 0.00094669, 0.16054},
  {44, 0.75, 2, 0.0016133, -0.15312},
  {38, 0.75, -2, 0.0014648, -2.70138},
  {47, 4.2, -4, 0.00048503, -2.97551},
  {49, 1.8, -2, 0.0005285, -0.91324},
  {28, 0.65, 0, 0.00084379, 2.58028},
  {65, 4.2, 1, 0.00033071, -0.86429},
  {53, 0.75, 3, 0.00070409, -1.22041},
  {33, 0.75, -1, 0.00080539, -2.99867},
  {39, 1.8, 3, 0.00048113, 1.59496},
  {23, 3.2, 3, 0.0003402, -0.43115},
  {43, 0.75, -1, 0.00068807, -0.07802},
  {55, 0.75, 1, 0.00048769, 0.66167},
  {64, 0.75, 3, 0.00045507, -2.33843},
  {59, 0.75, -3, 0.00040155, 1.97227},
  {46, 1.8, 0, 0.00026114, -0.55008},
  {49, 1.8, 3, 0.00024508, -0.72243},
  {77, 4.2, 1, 0.00014392, 0.79627},
  {67, 0.75, -1, 0.000333, 2.47269},
  {52, 1.8, -1, 0.00021127, -2.44647},
  {92, 4.2, 1, 0.00013143, 2.87071},
  {34, 4.2, 2, 0.00017084, -1.78331},
  {56, 0.75, -2, 0.00025431, 1.71002},
  {104, 4.2, 1, 0.00010973, -1.81071},
  {61, 0.75, -4, 0.00024223, 1.50053},
  {77, 0.75, -3, 0.00020265, -2.83965},
  {116, 4.2, 1, 8.807e-05, -0.10968},
  {34, 1.8, -3, 0.00016014, 2.36193},
  {3, 1.35, 0, 0.25383, 0.43597},
  {4, 0.65, -3, 0.32134, 2.32633},
  {2, 0.65, -4, 0.056689, -1.49264},
  {5, 0.65, -4, 0.095286, 2.79477},
  {7, 1.35, -1, 0.03894, 2.85578},
  {1, 0.65, 0, 0.019798, -0.03634},
  {8, 1.35, 3, 0.018262, 1.7671},
  {9, 0.65, -2, 0.012608, 1.06982},
  {11, 0.65, 1, 0.0054665, 1.88394},
  {7, 1.35, 1, 0.0027396, 0.35908},
  {12, 0.65, -4, 0.0013301, -3.13181},
  {16, 1.35, -3, 0.0004285, -2.98791},
  {10, 0.65, -4, 0.0015199, -0.30862},
  {14, 0.65, 1, 0.00036497, 0.63575},
  {108, 0.75, -1, 0.00050726, 0.23633},
  {116, 0.75, -1, 0.00044114, 2.9035},
  {16, 3.2, -4, 0.0001559, 2.77118},
  {18, 0.65, 1, 0.00016881, -1.03426},
  {2, 0.65, 0, 0.15992, 2.81736},
  {10, 1.35, -4, 0.20971, 2.29018},
  {0, 1.0, 3, 0.094651, -3.01011},
  {18, 0.65, 2, 0.17286, -1.64478},
  {12, 0.65, -1, 0.13776, 1.45535},
  {9, 0.65, 0, 0.078946, 2.38814},
  {3, 0.65, -1, 0.052922, -0.87904},
  {16, 0.65, 3, 0.064716, 1.54733},
  {7, 0.65, -1, 0.03863, 0.97614},
  {4, 0.65, -4, 0.028845, -2.36099},
  {20, 0.65, 2, 0.053526, -3.03324},
  {14, 0.65, -1, 0.049675, -2.75022},
  {13, 1.35, 3, 0.031466, 0.26243},
  {34, 0.75, 2, 0.034423, 2.07273},
  {38, 0.75, 3, 0.034677, 0.49427},
  {6, 0.65, 3, 0.012342, -0.86415},
  {17, 0.65, -1, 0.041476, -1.92265},
  {5, 0.65, -1, 0.012883, -1.43723},
  {35, 1.8, -1, 0.014426, 1.2582},
  {21, 0.65, 3, 0.024147, 2.32962},
  {25, 0.65, -3, 0.017749, -1.68978},
  {15, 0.65, -1, 0.013452, -0.30751},
  {34, 1.8, -3, 0.011054, -2.18501},
  {27, 0.65, 0, 0.011368, -0.51852},
  {19, 0.65, -2, 0.0080457, 0.86574},
  {23, 0.65, 2, 0.0098242, -1.19808},
  {39, 0.75, -1, 0.012499, 0.86596},
  {30, 1.35, 1, 0.0048495, -0.25344},
  {30, 1.35, -3, 0.006832, 0.72889},
  {12, 1.35, 1, 0.015924, -1.9976},
  {48, 4.2, 3, 0.0020933, -0.05003},
  {36, 0.75, 2, 0.0051627, -2.74231},
  {72, 4.2, 3, 0.0016194, 0.07054},
  {26, 0.65, 3, 0.0067745, 2.04258},
  {59, 4.2, 3, 0.00173, 0.03434},
  {85, 4.2, 3, 0.0014695, -0.03025},
  {40, 0.75, -2, 0.0046982, -2.11681},
  {8, 0.65, -4, 0.015508, -0.50918},
  {102, 4.2, 3, 0.0010384, 0.1441},
  {30, 1.35, 3, 0.0029477, 0.36122},
  {119, 4.2, 3, 0.00093555, 0.18777},
  {44, 1.8, -4, 0.0016845, -2.99318},
  {37, 0.75, -2, 0.0026991, -2.46213},
  {51, 4.2, 0, 0.00061162, -1.38151},
  {58, 1.8, -3, 0.00080755, 3.11103},
  {81, 1.8, -4, 0.001178, -0.38061},
  {41, 0.75, 2, 0.0013177, 1.88184},
  {43, 0.75, 0, 0.0011967, 2.43416},
  {62, 0.75, 1, 0.0012974, -0.42408},
  {94, 1.8, 3, 0.00099028, 0.24146},
  {23, 1.35, -2, 0.00025323, -0.33093},
  {110, 1.8, 3, 0.00083709, 0.1101},
  {127, 1.8, 3, 0.00073161, 0.0071},
  {62, 1.8, -3, 0.00074832, 1.75714},
  {84, 0.75, -1, 0.0010306, 1.48021},
  {75, 4.2, -3, 0.0003423, -1.01609},
  {49, 1.8, 2, 0.00057687, -2.61173},
  {58, 1.8, -1, 0.00050475, 0.56388},
  {46, 0.75, -1, 0.00076535, -2.78508},
  {28, 0.65, -3, 0.0033312, -3.00069},
  {67, 1.8, 0, 0.00047052, -1.26571},
  {77, 1.8, 3, 0.000592, 1.31446},
  {54, 0.75, 3, 0.00060472, 1.26209},
  {94, 4.2, 0, 0.0002012, -1.19454},
  {66, 4.2, -2, 0.00023797, -0.38193},
  {82, 0.75, -1, 0.00046137, -1.62233},
  {114, 4.2, 2, 0.00018795, 1.85972},
  {90, 4.2, 2, 0.00017629, 2.09367},
  {73, 1.8, 1, 0.00022795, -2.50884},
  {23, 1.35, 0, 0.0010222, -0.30206},
  {87, 0.75, -1, 0.00039187, -1.18539},
  {96, 4.2, -4, 0.00015815, -1.20942},
  {120, 4.2, 0, 0.00012493, -0.71262},
  {58, 1.8, 1, 0.0001991, -3.1388},
  {65, 1.8, 3, 0.00025717, 0.75674},
  {123, 4.2, -4, 0.00014625, -2.93733},
  {106, 0.75, 1, 0.00035134, -2.38625},
  {105, 1.8, -2, 0.00021561, -1.99773},
  {75, 1.8, -1, 0.00017446, 2.30263},
  {113, 4.2, -4, 0.00012264, -1.18404},
  {42, 0.75, -3, 0.00030469, -2.33454},
  {68, 0.75, -4, 0.00027266, 2.78127},
  {32, 0.65, 0, 0.0015369, -2.06627},
  {102, 0.75, -1, 0.0001953, 2.94496},
  {112, 0.75, 0, 0.00016673, -0.28454},
  {125, 0.75, -2, 0.00016463, 1.45019},
  {86, 4.2, 1, 7.506e-05, 2.9702},
  {70, 1.8, -1, 0.00010225, 0.55809},
  {55, 4.2, -2, 7.9094e-05, 0.43676},
  {98, 1.8, 2, 9.764e-05, 1.61675},
  {127, 1.8, 1, 9.3913e-05, -0.27865},
  {49, 1.8, -1, 8.9468e-05, 1.43731},
  {2, 0.65, 3, 0.37304, 2.5119},
  {3, 1.35, 0, 0.16316, -0.19848},
  {0, 1.5, -2, 0.09379, -0.22471},
  {6, 0.65, 3, 0.12883, -0.50817},
  {12, 1.35, 0, 0.086423, -1.09512},
  {9, 0.65, -3, 0.086684, -2.94509},
  {11, 3.2, 2, 0.041313, 0.41376},
  {5, 0.65, -3, 0.048496, -2.46356},
  {11, 0.65, -3, 0.071148, 1.39256},
  {18, 0.65, -3, 0.065427, 2.39285},
  {30, 0.65, -1, 0.05692, -0.67106},
  {34, 0.75, -1, 0.045042, 1.83498},
  {7, 0.65, -1, 0.023158, 2.86222},
  {4, 0.65, 3, 0.02087, -0.64715},
  {15, 1.35, -3, 0.018498, -1.11737},
  {33, 4.2, 2, 0.013363, -3.07859},
  {18, 1.35, 0, 0.020633, -0.38401},
  {24, 3.2, -2, 0.012268, 2.48567},
  {10, 0.65, 1, 0.02929, -1.32191},
  {34, 4.2, -4, 0.01076, 0.71876},
  {37, 0.75, 0, 0.02323, 1.50796},
  {27, 0.65, 1, 0.018538, -0.87735},
  {23, 3.2, -3, 0.0088231, -1.22002},
  {32, 0.65, -1, 0.017262, 2.30697},
  {43, 4.2, -2, 0.0068941, -1.36626},
  {45, 4.2, 2, 0.0059147, -1.05827},
  {8, 0.65, 2, 0.026408, 1.88883},
  {24, 0.65, 1, 0.014703, 2.76844},
  {40, 0.75, -3, 0.011903, 2.9565},
  {15, 1.35, -1, 0.0055154, -2.60289},
  {59, 4.2, 2, 0.0038245, 0.54058},
  {58, 4.2, -2, 0.003877, 0.22735},
  {45, 4.2, 0, 0.0043253, 2.54476},
  {20, 0.65, 0, 0.0048096, -2.93737},
  {28, 1.35, -3, 0.0076686, 0.86102},
  {37, 1.8, 2, 0.0071725, -2.27632},
  {15, 1.35, 3, 0.0034576, -3.11786},
  {54, 0.75, 2, 0.0054522, -0.38035},
  {46, 1.8, -4, 0.0031615, 2.78902},
  {41, 1.8, 0, 0.0031605, 0.41279},
  {68, 4.2, -2, 0.001779, 0.93998},
  {25, 0.65, 1, 0.008055, -0.14912},
  {69, 4.2, 2, 0.0017809, 0.95978},
  {36, 4.2, -3, 0.0019409, -2.02575},
  {57, 1.8, -3, 0.0018126, -1.80611},
  {51, 1.8, -2, 0.0028587, 8e-05},
  {64, 0.75, -4, 0.0014877, 0.25052},
  {51, 0.75, 1, 0.0026915, 2.55264},
  {19, 1.35, 2, 0.0027353, 1.49927},
  {48, 0.75, -4, 0.0024477, -1.47619},
  {37, 4.2, 1, 0.0012048, -0.21388},
  {76, 0.75, -1, 0.0024729, -0.92389},
  {56, 0.75, 1, 0.003058, -2.03897},
  {88, 4.2, -2, 0.00071377, -2.54058},
  {63, 4.2, 1, 0.00088881, 0.40812},
  {80, 0.75, -1, 0.0016676, 1.34623},
  {86, 1.8, 2, 0.00087635, -2.32991},
  {34, 4.2, 3, 0.00091716, 1.61709},
  {25, 3.2, -4, 0.0025588, 0.25796},
  {78, 0.75, 1, 0.0011981, -0.28755},
  {57, 4.2, -1, 0.0005362, 0.38073},
  {97, 4.2, 2, 0.00039542, -1.61096},
  {63, 0.75, -2, 0.0014567, 1.17515},
  {72, 0.75, 0, 0.0014187, 2.8152},
  {74, 0.75, 0, 0.0010949, -0.43173},
  {51, 1.8, -4, 0.00047091, -0.87557},
  {43, 0.75, -4, 0.0010228, 1.96425},
  {99, 4.2, -2, 0.00023441, -1.69},
  {79, 0.75, -4, 0.00073068, -1.0407},
  {86, 1.8, -3, 0.00035362, 2.05236},
  {22, 0.65, 1, 0.0040525, -0.06453},
  {84, 0.75, 1, 0.00072605, 2.51222},
  {60, 1.8, -4, 0.00038091, 0.22532},
  {98, 1.8, 0, 0.00031036, 0.16217},
  {82, 0.75, -1, 0.0004843, -2.8552},
  {97, 1.8, -3, 0.0002984, -1.35284},
  {90, 1.8, 2, 0.00024714, -3.04169},
  {53, 0.75, 0, 0.00083292, 1.18399},
  {67, 1.8, -3, 0.00027885, 0.15746},
  {29, 0.65, 2, 0.0017479, 2.84444},
  {112, 1.8, 2, 0.0001534, -0.07902},
  {77, 0.75, -3, 0.00032974, -2.88599},
  {91, 1.8, -3, 0.00020899, 2.76172},
  {102, 0.75, -4, 0.00027915, 0.91727},
  {122, 1.8, -2, 0.00016548, 2.35091},
  {73, 1.8, -4, 0.00012969, -0.20991},
  {108, 1.8, 1, 0.00012002, -1.92449},
  {124, 1.8, 1, 0.00012303, -1.82563},
  {68, 1.8, -1, 0.00015061, -0.83449},
  {45, 4.2, -1, 9.6e-05, -0.36734},
  {108, 1.8, -3, 0.00012466, -1.87821},
  {90, 1.8, 0, 0.00010382, -2.04812},
  {81, 0.75, 3, 0.00015562, 0.18708},
  {95, 1.8, 3, 0.0001105, 0.04894},
  {116, 1.8, 2, 9.5273e-05, -1.35379},
  {4, 3.2, 1, 0.11159, -2.73745},
  {4, 3.2, -3, 0.098899, -2.92312},
  {12, 3.2, 2, 0.085397, -1.32999},
  {12, 3.2, -2, 0.1096, -1.42401},
  {6, 1.35, -1, 0.078922, -1.4935},
  {5, 3.2, -4, 0.036659, 0.57316},
  {2, 3.2, -1, 0.034325, 2.44198},
  {24, 0.65, -1, 0.11228, 0.38857},
  {10, 1.35, -4, 0.025741, -2.51246},
  {12, 3.2, 1, 0.031659, 1.58759},
  {20, 0.65, -2, 0.042232, -1.22439},
  {5, 3.2, 2, 0.02646, -2.20943},
  {18, 0.65, -1, 0.042008, 0.42489},
  {13, 1.35, -4, 0.024497, -2.39025},
  {22, 1.35, 2, 0.025134, -0.15634},
  {16, 1.35, -3, 0.024343, 1.46012},
  {28, 3.2, -1, 0.018426, -2.70162},
  {40, 0.75, 0, 0.035022, -2.8889},
  {32, 0.65, 3, 0.035003, -2.04041},
  {26, 1.35, -3, 0.020547, -0.95909},
  {8, 0.65, -1, 0.074875, 0.48467},
  {35, 1.8, 3, 0.01701, 1.78619},
  {35, 1.8, -1, 0.017762, 1.62122},
  {44, 0.75, -4, 0.026418, 2.53284},
  {29, 0.65, 3, 0.020562, -2.65407},
  {40, 1.8, -4, 0.015528, -2.55046},
  {45, 0.75, 0, 0.0041488, -2.92276},
  {72, 0.75, 3, 0.020796, 1.55497},
  {56, 0.75, 2, 0.017821, -2.12643},
  {48, 0.75, -2, 0.019706, 0.78034},
  {17, 1.35, 3, 0.021424, -1.90969},
  {88, 0.75, -2, 0.014834, -0.1094},
  {12, 3.2, 0, 0.024095, 2.925},
  {52, 0.75, -4, 0.011616, -0.46497},
  {80, 0.75, 3, 0.01548, -1.17586},
  {43, 0.75, 0, 0.012356, 2.96333},
  {76, 0.75, -1, 0.015969, 2.22262},
  {64, 0.75, -3, 0.013589, 2.81924},
  {50, 0.75, 2, 0.0069577, 1.59003},
  {38, 0.75, -2, 0.014155, -2.38623},
  {22, 1.35, -1, 0.0082185, 2.52984},
  {60, 0.75, 3, 0.0080122, 2.60479},
  {84, 0.75, 0, 0.01155, 2.18268},
  {72, 1.8, -2, 0.0097425, 0.95719},
  {26, 1.35, 1, 0.0053851, 1.65508},
  {56, 1.8, -2, 0.0071444, -2.42626},
  {32, 1.35, -2, 0.0059369, -0.98114},
  {46, 0.75, -4, 0.013739, -1.39355},
  {7, 3.2, 3, 0.01864, -2.40036},
  {67, 4.2, 0, 0.0022482, 1.92322},
  {77, 1.8, 2, 0.0053814, 0.58126},
  {61, 1.8, -2, 0.0051468, -0.35429},
  {88, 0.75, 2, 0.0088915, -0.3844},
  {19, 0.65, 2, 0.011001, -1.74746},
  {52, 0.75, 0, 0.0082286, -0.96888},
  {96, 0.75, -1, 0.0043753, -1.87601},
  {68, 0.75, 3, 0.0059037, -1.44358},
  {104, 0.75, -4, 0.0039687, -2.12089},
  {79, 1.8, -1, 0.0038373, -1.5645},
  {37, 0.75, 1, 0.0043005, 0.8706},
  {62, 4.2, 1, 0.0028888, -3.05036},
  {85, 0.75, -4, 0.0040403, 2.16651},
  {73, 1.8, -3, 0.0051133, -2.11956},
  {112, 0.75, 3, 0.0031975, 2.23193},
  {49, 0.75, -4, 0.0056181, -0.72009},
  {82, 0.75, -3, 0.0044329, -0.60645},
  {66, 1.8, -1, 0.0028228, -1.8233},
  {31, 1.35, 0, 0.0041309, -0.98456},
  {42, 1.8, 2, 0.0012684, -3.12285},
  {96, 0.75, 3, 0.0039604, -1.64246},
  {128, 0.75, 1, 0.0027042, 2.48861},
  {92, 0.75, 3, 0.0028981, -2.4193},
  {16, 3.2, -1, 0.022057, -2.46592},
  {104, 0.75, 0, 0.0034319, -2.10663},
  {25, 3.2, 3, 0.0013937, -0.53367},
  {34, 0.75, 1, 0.0040524, 2.06351},
  {73, 1.8, 1, 0.0018999, 0.54174},
  {54, 0.75, -4, 0.0022234, -2.76382},
  {108, 0.75, -2, 0.0019081, 1.57604},
  {65, 1.8, 2, 0.0015076, -0.76106},
  {86, 0.75, 0, 0.0031534, -0.29219},
  {124, 0.75, 3, 0.0016508, 1.25217},
  {126, 4.2, -2, 0.00071856, -2.97729},
  {112, 0.75, -1, 0.0018887, 2.25489},
  {90, 0.75, 3, 0.0014504, 0.59531},
  {92, 1.8, -1, 0.00080286, 2.78249},
  {22, 1.35, -4, 0.0055748, 1.43631},
  {116, 0.75, 0, 0.0012462, -0.60737},
  {62, 1.8, 0, 0.001463, -2.26669},
  {122, 4.2, 0, 0.00040527, -3.09813},
  {108, 1.8, 2, 0.00058652, 2.46941},
  {57, 1.8, 0, 0.00074492, 1.13485},
  {76, 1.8, -4, 0.0006897, -1.21695},
  {47, 0.75, 1, 0.01388, -0.00867},
  {114, 0.75, -1, 0.00076126, -0.40921},
  {83, 0.75, 3, 0.0013203, -0.27263},
  {120, 0.75, 3, 0.00065586, 1.99453},
  {41, 1.8, -2, 0.0029587, 0.44937},
  {81, 0.75, 0, 0.00090589, 0.53646},
  {117, 0.75, -4, 0.00059016, -0.58528},
  {106, 0.75, -1, 0.00064551, 2.79099},
  {98, 0.75, -3, 0.00053666, -2.29194},
  {68, 1.8, -3, 0.00052707, 0.82384},
  {126, 1.8, -4, 0.00040374, 2.13696},
  {94, 0.75, 3, 0.00050911, 1.66983},
  {2, 1.35, -1, 0.43616, 1.31559},
  {2, 1.35, -4, 0.16487, -1.31444},
  {4, 0.65, -1, 0.24876, -1.80337},
  {1, 3.2, 2, 0.11173, 2.94849},
  {6, 1.35, -2, 0.040991, -0.71024},
  {7, 1.35, 2, 0.012132, 2.56996},
  {9, 0.65, -1, 0.019923, 1.89507},
  {8, 3.2, -4, 0.0043674, 1.21182},
  {12, 1.35, 2, 0.0030886, 1.36061},
  {10, 0.65, 3, 0.0089217, -0.91901},
  {17, 0.65, -2, 0.0076886, 1.56543},
  {5, 0.65, 2, 0.046408, -0.29366},
  {15, 0.65, -3, 0.002167, -2.90104},
  {12, 1.35, -1, 0.0071832, 0.02943},
  {16, 1.35, 1, 0.0015776, -1.18068},
  {19, 0.65, -3, 0.0016392, -1.14732},
  {12, 1.35, -3, 0.0086786, 2.28161},
  {20, 1.35, 1, 0.00075591, -1.85777},
  {14, 0.65, 0, 0.0044057, -1.59794},
  {22, 1.35, 3, 0.00033752, -0.61327},
  {0, 3.0, 1, 0.88473, -0.81846},
  {2, 0.65, -4, 0.087805, -2.1895},
  {7, 0.65, 1, 0.073354, -1.83595},
  {4, 1.35, -1, 0.03594, 2.93614},
  {10, 0.65, 2, 0.038929, 0.95042},
  {8, 3.2, -4, 0.016783, 1.73555},
  {5, 0.65, -3, 0.023331, -0.0667},
  {15, 0.65, 0, 0.017732, 1.65989},
  {9, 0.65, -1, 0.011896, 1.62287},
  {17, 0.65, 3, 0.013402, -0.48971},
  {19, 1.35, -1, 0.0054733, 0.99339},
  {13, 0.65, -1, 0.0055978, -3.06402},
  {27, 0.65, 3, 0.0087218, 0.16221},
  {5, 1.35, 2, 0.002122, -2.77806},
  {21, 1.35, -4, 0.0045368, -1.93507},
  {21, 3.2, 1, 0.0027177, 2.29664},
  {13, 3.2, -3, 0.0023473, 2.96634},
  {29, 0.65, 3, 0.0029853, -1.56607},
  {6, 0.65, -1, 0.0039622, -1.09212},
  {25, 1.35, 0, 0.0017232, 1.44056},
  {14, 1.35, 3, 0.0011347, 0.38949},
  {24, 1.35, -3, 0.0014776, 0.38559},
  {11, 0.65, 0, 0.0013042, -0.71576},
  {33, 0.75, 1, 0.0013953, -0.00145},
  {19, 1.35, -3, 0.0011586, -1.82344},
  {16, 0.65, -2, 0.00089394, 1.13904},
  {30, 3.2, -2, 0.00042848, -1.86397},
  {40, 4.2, 0, 0.00019456, 1.06702},
  {25, 1.35, 3, 0.00053233, -1.85665},
  {34, 0.75, -4, 0.00047282, -1.41787},
  {29, 3.2, -1, 0.00022629, 2.94002},
  {51, 4.2, 0, 0.00013802, 0.52005},
  {37, 1.8, -2, 0.00017503, 1.84782},
  {31, 0.65, 2, 0.00023541, 2.82457},
  {83, 4.2, 0, 0.00012013, 0.90099},
  {23, 0.65, 0, 0.00050495, -0.46358},
  {41, 0.75, -4, 0.00019716, -1.10966},
  {36, 0.75, 2, 0.00016527, 1.81047},
  {75, 0.75, 3, 0.00018646, 1.75162},
  {1, 1.35, -1, 0.34584, 1.46208},
  {7, 1.35, -3, 0.10513, -0.9349},
  {3, 0.65, -3, 0.090511, 1.7389},
  {12, 0.65, -3, 0.10745, 1.49668},
  {8, 1.35, 2, 0.06505, -1.31498},
  {4, 0.65, 2, 0.054164, 1.12826},
  {14, 1.35, -4, 0.035179, -2.19432},
  {10, 0.65, -3, 0.043789, -1.14148},
  {16, 1.35, -2, 0.033542, 0.96561},
  {20, 0.65, 2, 0.033067, -1.28232},
  {11, 0.65, 1, 0.022914, 2.43587},
  {2, 0.65, 2, 0.011387, -1.21645},
  {20, 1.35, -3, 0.020082, 0.10886},
  {26, 0.65, 1, 0.020432, -1.75283},
  {31, 0.65, 2, 0.015813, 0.45698},
  {17, 1.35, 3, 0.0081719, 2.68255},
  {9, 3.2, -1, 0.0052752, -1.01437},
  {22, 0.65, -1, 0.012351, -0.94152},
  {14, 1.35, 0, 0.014134, -2.86726},
  {24, 0.65, 0, 0.0091352, 3.1091},
  {17, 1.35, 0, 0.0069298, 0.67088},
  {5, 0.65, -1, 0.0056959, 1.00516},
  {29, 1.35, -1, 0.0058764, 2.62581},
  {29, 1.35, 3, 0.0058007, 2.55201},
  {6, 0.65, 2, 0.0029197, -0.86693},
  {33, 0.75, -4, 0.0035343, -1.63003},
  {25, 3.2, -4, 0.0013207, 1.79738},
  {15, 1.35, 2, 0.0067009, 0.90379},
  {77, 0.75, 2, 0.0029894, 2.59144},
  {36, 0.75, -3, 0.0019332, -1.9328},
  {34, 0.75, -1, 0.0015943, -3.05473},
  {82, 0.75, 1, 0.0018086, 1.95756},
  {88, 0.75, 3, 0.0020678, -1.47109},
  {96, 0.75, -3, 0.001864, -1.27625},
  {32, 0.65, -1, 0.0014677, -1.16439},
  {27, 0.65, -2, 0.0014297, 2.18114},
  {20, 1.35, -1, 0.002005, 1.10028},
  {93, 1.8, -2, 0.0009551, 2.47256},
  {89, 0.75, -3, 0.0013833, 0.39395},
  {120, 0.75, -3, 0.00097821, -1.67615},
  {94, 1.8, 3, 0.0005864, -2.59474},
  {79, 4.2, -1, 0.0005454, -2.70677},
  {100, 0.75, -4, 0.0010463, -1.83026},
  {80, 1.8, 3, 0.00049717, -2.56595},
  {128, 4.2, -1, 0.00046829, -2.0287},
  {37, 0.75, 0, 0.00075675, 2.46239},
  {86, 0.75, -1, 0.0007888, 1.4044},
  {122, 0.75, -4, 0.00078669, -2.14972},
  {116, 0.75, -4, 0.00071324, -1.12563},
  {76, 0.75, -4, 0.0008445, -1.63459},
  {23, 0.65, 3, 0.00068909, 1.1256},
  {39, 0.75, -1, 0.00043327, -1.9511},
  {126, 1.8, -3, 0.0004345, -1.90064},
  {98, 0.75, -4, 0.00070364, 2.03793},
  {35, 0.75, 2, 0.00040961, -1.03617},
  {91, 0.75, -3, 0.00058757, -2.34993},
  {72, 0.75, -2, 0.00054834, 1.05613},
  {127, 0.75, 2, 0.00047673, -1.56988},
  {84, 0.75, 1, 0.00043715, -2.98982},
  {118, 0.75, 3, 0.00046191, -0.48335},
  {98, 1.8, -1, 0.00032565, -0.36347},
  {119, 0.75, 0, 0.00027741, -1.67424},
  {87, 0.75, 1, 0.00033256, 2.87972},
  {71, 1.8, -3, 0.00023262, -3.07763},
  {102, 0.75, 2, 0.00019644, 3.11552},
  {39, 1.8, 3, 0.00010471, 1.0875},
  {81, 0.75, -2, 0.00028757, 0.99472},
  {114, 0.75, -3, 0.00018222, 1.87572},
  {54, 1.8, -1, 9.9554e-05, 3.1277},
  {71, 1.8, 2, 0.00011127, 2.55818},
  {105, 4.2, -1, 6.6648e-05, -2.08557},
  {53, 4.2, -4, 5.2521e-05, 1.43332},
  {74, 0.75, -2, 0.00017254, 2.48622},
  {42, 0.75, 1, 0.00014453, 1.6842},
  {98, 1.8, 1, 8.409e-05, -1.28233},
  {2, 1.35, -1, 0.35099, 1.73945},
  {4, 3.2, 1, 0.1282, 2.09439},
  {5, 1.35, -3, 0.13217, 2.13489},
  {8, 0.65, 1, 0.17363, -0.39388},
  {12, 0.65, 0, 0.087727, 2.32674},
  {9, 0.65, -3, 0.063046, 0.08414},
  {16, 0.65, 0, 0.084035, 0.56347},
  {5, 1.35, -1, 0.049509, -1.69198},
  {6, 3.2, 3, 0.016257, -1.98786},
  {16, 1.35, -4, 0.026072, 0.63216},
  {13, 0.65, -2, 0.026912, 0.89292},
  {10, 0.65, 1, 0.041773, 0.12925},
  {0, 0.8, 2, 0.011012, 0.13327},
  {7, 0.65, -2, 0.040215, 1.0065},
  {18, 1.35, 0, 0.008579, -2.12794},
  {11, 0.65, -4, 0.028545, 2.63763},
  {14, 0.65, 1, 0.0066108, 0.89489},
  {19, 0.65, 3, 0.0041435, 0.39603},
  {22, 0.65, 2, 0.0026224, 2.48682},
  {33, 4.2, 2, 0.0009471, -3.03754},
  {16, 1.35, -2, 0.0027465, -1.20033},
  {24, 0.65, 1, 0.0019381, -1.79427},
  {48, 4.2, 2, 0.00063614, -2.97418},
  {26, 1.35, -4, 0.00075103, 0.48367},
  {31, 1.35, 0, 0.00052653, -2.3525},
  {65, 4.2, 2, 0.00051822, -3.0098},
  {21, 0.65, -3, 0.00086501, -0.45133},
  {82, 4.2, 2, 0.00038158, -3.00752},
  {27, 1.35, 1, 0.00044161, -0.96005},
  {99, 4.2, 2, 0.00034667, -3.00626},
  {116, 4.2, 2, 0.00028274, -3.00429},
  {32, 3.2, 3, 0.00035924, -1.69611},
  {30, 1.35, -3, 0.00053091, -2.28761},
  {38, 4.2, 0, 0.00030923, -2.1778},
  {23, 0.65, -2, 0.00038839, 1.25949},
  {43, 0.75, -1, 0.00049299, 2.69993},
  {48, 0.75, -2, 0.00045325, 3.02449},
  {31, 3.2, -1, 0.00027493, -2.60932},
  {56, 1.8, 2, 0.00030133, -3.1223},
  {74, 1.8, 2, 0.00029758, -3.02171},
  {128, 4.2, 2, 0.00025252, -2.99936},
  {40, 0.75, 2, 0.00042161, 2.92497},
  {90, 1.8, 2, 0.00025618, -3.00958},
  {108, 1.8, 2, 0.00022499, -3.02001},
  {64, 0.75, -2, 0.00032353, 2.73299},
  {32, 3.2, -2, 0.00011213, 2.30836},
  {20, 0.65, 0, 0.00099518, -1.5595},
  {50, 4.2, 0, 9.8999e-05, -1.9665},
  {40, 1.8, -1, 0.00018401, 0.70462},
  {60, 0.75, 1, 0.00020023, 0.47381},
  {37, 0.75, 3, 0.00020034, 1.79848},
  {44, 0.75, 3, 0.00016617, -0.32222},
  {67, 1.8, 0, 0.00010966, -1.49077},
  {25, 0.65, -1, 0.00012678, 0.29113},
  {57, 0.75, -3, 0.00013636, -2.26195},
  {0, 3.0, -1, 0.74395, 1.25034},
  {4, 0.65, 0, 0.16062, -0.02221},
  {6, 0.65, 2, 0.15835, 1.60669},
  {8, 0.65, 3, 0.15387, -0.59134},
  {2, 0.65, 3, 0.059968, -1.42682},
  {9, 0.65, -1, 0.046509, -0.63085},
  {4, 1.35, -3, 0.027238, 0.43265},
  {6, 1.35, -2, 0.011984, 0.36506},
  {10, 0.65, 3, 0.012211, 2.39811},
  {11, 0.65, -1, 0.0033171, 2.378},
  {5, 0.65, 3, 0.0040241, -1.45696},
  {15, 1.35, 0, 0.00083068, -1.16961},
  {12, 0.65, -4, 0.00084929, 2.80588},
  {13, 0.65, 0, 0.00054948, -0.58276},
  {22, 3.2, 0, 0.00027104, -0.96773},
  {2, 0.65, 2, 0.33687, 1.91487},
  {5, 3.2, -4, 0.14343, 0.48095},
  {8, 0.65, -1, 0.24858, -0.5631},
  {5, 0.65, 0, 0.13032, 0.62595},
  {9, 0.65, 3, 0.11798, -1.18753},
  {24, 0.65, -2, 0.10532, 2.04585},
  {0, 1.0, -1, 0.02841, -2.8689},
  {6, 0.65, -3, 0.068401, -1.70026},
  {12, 0.65, -2, 0.052989, -1.25998},
  {20, 0.65, -1, 0.054518, -2.32369},
  {26, 3.2, 1, 0.017308, 2.068},
  {32, 0.65, -2, 0.060635, 0.35988},
  {7, 0.65, 2, 0.039251, 2.73322},
  {16, 0.65, -1, 0.030473, 0.16807},
  {10, 0.65, -1, 0.023906, -2.65148},
  {13, 0.65, -4, 0.021914, -2.69608},
  {48, 0.75, 1, 0.018213, 3.1141},
  {33, 0.75, 2, 0.018189, 0.39233},
  {22, 0.65, -1, 0.0097836, 0.19351},
  {24, 3.2, 3, 0.029564, 2.28969},
  {18, 1.35, -3, 0.012894, -1.08019},
  {14, 0.65, -1, 0.010277, -2.93808},
  {36, 0.75, 0, 0.01361, 2.07893},
  {4, 0.65, 0, 0.032457, 0.3505},
  {18, 1.35, 3, 0.011945, -1.01153},
  {11, 0.65, 2, 0.0078756, 0.15026},
  {48, 0.75, -3, 0.015848, -3.07164},
  {15, 0.65, 3, 0.005597, 0.12962},
  {27, 1.35, -2, 0.0044248, -1.80789},
  {34, 0.75, -2, 0.0099796, -2.93402},
  {28, 1.35, 2, 0.023131, 1.72733},
  {40, 0.75, -4, 0.0057293, -2.85682},
  {27, 3.2, -4, 0.0069032, -1.80697},
  {36, 1.8, -4, 0.0026325, 2.20308},
  {18, 1.35, 0, 0.004493, -1.21193},
  {64, 0.75, -1, 0.0033079, 1.21499},
  {30, 1.35, -1, 0.008799, -3.07085},
  {44, 0.75, -1, 0.0027213, -0.23363},
  {38, 0.75, -2, 0.0019601, 2.4612},
  {60, 0.75, -1, 0.0025136, -0.00178},
  {56, 0.75, -3, 0.0027613, 1.64414},
  {41, 1.8, 1, 0.001017, 2.76193},
  {36, 1.8, 2, 0.0023921, 2.76796},
  {64, 1.8, 3, 0.0013498, 1.59609},
  {31, 1.35, -4, 0.021363, 1.89089},
  {53, 1.8, -1, 0.00092427, 0.20799},
  {79, 4.2, -1, 0.00043035, 0.27692},
  {26, 3.2, 0, 0.0059952, 2.04874},
  {59, 1.8, 3, 0.00082303, 0.1177},
  {96, 4.2, -1, 0.00034603, 0.26823},
  {57, 4.2, 1, 0.00037256, 1.886},
  {50, 0.75, -2, 0.00078222, -2.25365},
  {113, 4.2, -1, 0.00029906, 0.27467},
  {39, 0.75, 1, 0.0017378, -1.83798},
  {68, 1.8, -1, 0.0003523, 0.36884},
  {45, 0.75, 3, 0.00054668, -1.06735},
  {21, 0.65, 3, 0.025402, -1.60212},
  {125, 4.2, -1, 0.00025091, 0.27},
  {66, 0.75, 1, 0.00067037, 1.75827},
  {58, 0.75, -1, 0.00064887, 3.07114},
  {62, 0.75, -3, 0.00051522, 1.49403},
  {50, 1.8, 2, 0.00032911, -0.91665},
  {88, 1.8, -1, 0.00028652, 0.28373},
  {42, 0.75, -3, 0.00041133, -2.31323},
  {104, 1.8, -1, 0.00023637, 0.27652},
  {54, 1.8, -4, 0.00023855, -2.63101},
  {72, 0.75, 3, 0.00032945, -2.4846},
  {47, 1.8, -1, 0.00047308, 2.89427},
  {72, 1.8, -1, 0.00014432, 0.37315},
  {67, 0.75, -4, 0.00025018, 2.86847},
  {56, 1.8, 2, 0.00017231, 3.0351},
  {4, 3.2, 1, 0.15636, 0.28086},
  {3, 0.65, -3, 0.092663, -0.11322},
  {12, 1.35, 2, 0.07754, -2.17636},
  {7, 0.65, 1, 0.093576, 1.88309},
  {6, 1.35, -1, 0.059437, -1.67151},
  {15, 3.2, 1, 0.029474, 1.05119},
  {6, 3.2, 3, 0.014938, -3.07462},
  {16, 3.2, 0, 0.012034, -1.63554},
  {10, 1.35, -4, 0.016521, 1.1368},
  {9, 0.65, 0, 0.023989, 2.56228},
  {24, 1.35, 2, 0.01203, 2.8566},
  {19, 1.35, 2, 0.013964, 0.92335},
  {15, 0.65, -3, 0.0058696, 1.11616},
  {4, 0.65, -2, 0.012469, 1.31009},
  {29, 3.2, 1, 0.0054205, -2.64148},
  {22, 1.35, 1, 0.0090546, 2.36135},
  {1, 0.65, -3, 0.0027148, 1.94804},
  {11, 3.2, -2, 0.0041412, 1.81492},
  {17, 1.35, 3, 0.0053391, -1.06194},
  {18, 3.2, -1, 0.0018517, -2.70173},
  {36, 1.8, 1, 0.0041374, -1.1085},
  {21, 3.2, -3, 0.0020447, -0.6415},
  {33, 4.2, 0, 0.0014817, -1.07482},
  {11, 1.35, 0, 0.0042309, -0.80972},
  {44, 4.2, 1, 0.0013285, 0.32357},
  {9, 3.2, -3, 0.00090262, 0.90237},
  {26, 0.65, 0, 0.002046, -1.96746},
  {24, 3.2, -4, 0.00080524, 0.11122},
  {41, 4.2, 2, 0.00070072, 2.48284},
  {50, 1.8, 1, 0.0012918, 2.47421},
  {32, 1.35, 2, 0.0011168, 1.11445},
  {43, 4.2, 0, 0.00047281, 0.64675},
  {57, 4.2, 2, 0.00044845, 1.99799},
  {28, 1.35, -3, 0.00049589, 1.67059},
  {62, 1.8, 2, 0.00066141, 0.08925},
  {37, 1.8, -1, 0.00033719, -1.62687},
  {45, 0.75, 3, 0.00061126, 3.03137},
  {31, 1.35, -1, 0.00035935, 3.07126},
  {41, 0.75, -3, 0.00050872, 1.6333},
  {71, 1.8, 1, 0.00024631, -0.30561},
  {52, 1.8, 0, 0.00026968, 1.27531},
  {24, 1.35, -1, 0.00024436, 0.53652},
  {36, 4.2, -3, 9.2215e-05, -0.79172},
  {48, 0.75, 3, 0.00035981, 1.00049},
  {59, 4.2, 1, 0.00013439, 2.15771},
  {79, 4.2, 1, 0.00011404, 0.85873},
  {77, 4.2, 2, 0.00010959, 0.05714},
  {37, 1.8, 3, 0.00010786, -0.50566},
  {94, 4.2, 1, 8.0558e-05, 2.27696},
  {47, 4.2, -3, 9.4057e-05, -1.53451},
  {55, 4.2, 3, 7.3413e-05, -1.90159},
  {28, 1.35, 3, 0.0001039, 2.23518},
  {68, 0.75, 1, 0.00018393, -1.68501},
  {52, 4.2, -1, 7.0482e-05, 1.99336},
  {20, 3.2, -2, 9.5945e-05, -2.33835},
  {56, 1.8, -3, 8.2379e-05, 2.37392},
  {1, 3.2, 2, 0.12445, -1.62596},
  {3, 1.35, -3, 0.16608, -2.05633},
  {6, 1.35, -3, 0.1138, -0.85366},
  {0, 1.0, 0, 0.09962, -0.11413},
  {5, 0.65, 2, 0.098571, 2.82546},
  {10, 1.35, -2, 0.041322, -1.21812},
  {7, 1.35, 3, 0.03802, 0.90648},
  {15, 3.2, -2, 0.017909, -2.10509},
  {4, 0.65, -1, 0.033968, -1.55472},
  {11, 3.2, 0, 0.011579, -2.61742},
  {7, 0.65, 0, 0.025, 2.23048},
  {21, 3.2, -2, 0.010374, 2.17111},
  {21, 3.2, 0, 0.0057032, 2.89859},
  {11, 1.35, 3, 0.0060707, 3.06578},
  {15, 0.65, 1, 0.0059311, 2.95704},
  {33, 4.2, 0, 0.0036582, 2.9612},
  {29, 3.2, -2, 0.0041838, 0.2311},
  {15, 3.2, -3, 0.0030194, 2.00438},
  {18, 1.35, 2, 0.0031298, -0.98912},
  {48, 4.2, 0, 0.0023972, 3.01462},
  {27, 3.2, -1, 0.002775, -0.90413},
  {63, 4.2, 0, 0.0017667, 3.01693},
  {16, 3.2, -1, 0.0021251, 1.73358},
  {79, 4.2, 0, 0.0014543, 3.02145},
  {37, 1.8, -2, 0.0014558, -1.01143},
  {13, 1.35, 2, 0.0018884, -1.82101},
  {96, 4.2, 0, 0.001212, 3.02207},
  {21, 1.35, 3, 0.0011449, -2.24326},
  {113, 4.2, 0, 0.00096414, 3.03198},
  {41, 0.75, -1, 0.0027627, -2.3319},
  {30, 1.35, 1, 0.0014976, -0.28778},
  {24, 1.35, -4, 0.00093553, 3.02329},
  {125, 4.2, 0, 0.00084624, 3.03071},
  {56, 1.8, 0, 0.0012166, 3.06374},
  {71, 1.8, 0, 0.0012732, 3.07592},
  {34, 4.2, -1, 0.00079138, 2.06418},
  {46, 4.2, -2, 0.00062394, 3.12566},
  {87, 1.8, 0, 0.00091498, 3.10171},
  {33, 0.75, -4, 0.0010831, 2.12575},
  {105, 1.8, 0, 0.00093422, 3.0158},
  {37, 0.75, 2, 0.00088639, 0.23456},
  {19, 1.35, -3, 0.0012965, -2.46463},
  {35, 0.75, 3, 0.00068733, 1.1436},
  {44, 0.75, 1, 0.00076717, 0.59018},
  {28, 1.35, -4, 0.00043311, 2.87917},
  {26, 1.35, 1, 0.00061912, 2.4079},
  {49, 4.2, -1, 0.00024281, 0.15101},
  {56, 4.2, -2, 0.00023073, 0.98021},
  {51, 4.2, 1, 0.00016909, -0.91357},
  {39, 0.75, 2, 0.00042489, -1.3093},
  {91, 0.75, 0, 0.00041316, 3.03826},
  {15, 3.2, -4, 0.00027091, 3.02856},
  {74, 4.2, 1, 0.00018464, 0.80237},
  {70, 4.2, -1, 0.00019779, -0.83823},
  {101, 0.75, 0, 0.00029647, 3.11997},
  {41, 1.8, -3, 0.00029805, 2.11039},
  {83, 4.2, -1, 0.00012031, -0.49344},
  {62, 4.2, 1, 0.00011806, 0.4223},
  {109, 4.2, 1, 0.00010849, -1.02039},
  {108, 4.2, -1, 0.00012814, 0.72172},
  {89, 0.75, 1, 0.0003284, 2.04339},
  {119, 1.8, 0, 0.00018745, 3.02256},
  {48, 1.8, 2, 0.00013179, -0.45039},
  {26, 0.65, -4, 0.00040474, 0.85998},
  {22, 3.2, 1, 9.6976e-05, -0.61409},
  {31, 1.35, 3, 0.00013546, -0.48118},
  {67, 4.2, -2, 7.0933e-05, -1.26889},
  {95, 4.2, 1, 8.8862e-05, -0.30349},
  {96, 1.8, -1, 0.00011135, -0.02996},
  {83, 1.8, 1, 0.00010911, -0.0055},
  {44, 1.8, -4, 9.3595e-05, 0.91433},
  {90, 0.75, -4, 0.0001356, 2.53478},
  {103, 1.8, 2, 8.5138e-05, -1.12996},
  {0, 1.5, 0, 0.42525, 0.13672},
  {4, 1.35, -2, 0.15711, -2.78966},
  {4, 1.35, 2, 0.11185, -0.76869},
  {3, 3.2, -3, 0.036073, 1.30462},
  {7, 1.35, 1, 0.032127, -2.29893},
  {12, 1.35, 1, 0.033311, 0.80606},
  {13, 0.65, -3, 0.033625, -0.98598},
  {8, 1.35, -4, 0.01053, -1.45005},
  {16, 1.35, -1, 0.018558, -2.96916},
  {5, 0.65, 2, 0.030446, 1.02502},
  {25, 1.35, 3, 0.014809, 2.56326},
  {8, 1.35, -2, 0.013996, -2.04249},
  {18, 1.35, 3, 0.0093993, 2.44722},
  {27, 0.65, -1, 0.012399, 0.09126},
  {10, 0.65, -4, 0.011468, -2.18543},
  {22, 0.65, 0, 0.0067171, -2.72475},
  {16, 3.2, -3, 0.0025899, 1.21746},
  {41, 1.8, -2, 0.0050959, 0.2187},
  {37, 4.2, 0, 0.0026111, -2.62871},
  {25, 1.35, -2, 0.004457, 0.93639},
  {43, 1.8, -4, 0.0041798, 0.74409},
  {12, 3.2, 0, 0.0027616, -0.43281},
  {33, 0.75, -3, 0.0042493, 1.00066},
  {49, 4.2, 0, 0.0020936, -2.88276},
  {20, 0.65, 3, 0.002731, -0.43976},
  {30, 0.65, -1, 0.0036057, 1.36028},
  {37, 0.75, -3, 0.0034881, -0.06954},
  {18, 3.2, 1, 0.0010671, -2.31167},
  {43, 1.8, 0, 0.0029302, 1.64477},
  {65, 4.2, 0, 0.0010363, 3.02248},
  {44, 1.8, 2, 0.0017032, -0.48975},
  {48, 0.75, -3, 0.0024008, -2.7574},
  {34, 1.8, -1, 0.0015682, -2.86092},
  {24, 1.35, 0, 0.0012329, -2.09356},
  {54, 1.8, -2, 0.0011418, 0.56552},
  {79, 4.2, 0, 0.00073691, 2.70277},
  {40, 0.75, 3, 0.0021599, -2.85716},
  {75, 4.2, -1, 0.0007972, 1.55312},
  {55, 1.8, 1, 0.0011422, 2.4565},
  {29, 1.35, -4, 0.00066134, -0.23359},
  {94, 4.2, 0, 0.00058676, -2.98806},
  {12, 0.65, -4, 0.0013656, -0.98112},
  {79, 4.2, -2, 0.00048478, 3.08343},
  {20, 1.35, -1, 0.00076349, -0.2049},
  {112, 4.2, 0, 0.00042687, -3.00254},
  {71, 1.8, 2, 0.00081143, 1.26108},
  {33, 1.8, 3, 0.00071267, -2.1357},
  {57, 1.8, 3, 0.00051105, 0.1947},
  {59, 0.75, -1, 0.0009067, -2.58559},
  {49, 0.75, 1, 0.00076653, -0.66191},
  {38, 0.75, 3, 0.0010674, 0.25902},
  {124, 4.2, 0, 0.00034872, -3.00682},
  {57, 4.2, -3, 0.00029666, -2.14948},
  {66, 1.8, -3, 0.00045358, 2.75814},
  {50, 4.2, -1, 0.00026598, 1.72574},
  {28, 0.65, 0, 0.00058483, -0.67662},
  {6, 0.65, -2, 0.00071616, -2.64356},
  {36, 4.2, 1, 0.0002738, -0.59459},
  {62, 0.75, 1, 0.00065963, -0.77965},
  {70, 0.75, -3, 0.00030912, -0.50623},
  {83, 4.2, 3, 0.00014444, 1.47437},
  {73, 1.8, 0, 0.00046952, -2.89962},
  {102, 1.8, 0, 0.00031557, 3.05555},
  {86, 0.75, -1, 0.00050127, 1.96114},
  {76, 1.8, -4, 0.00029032, 1.74163},
  {95, 4.2, -2, 0.00019863, -2.4852},
  {89, 0.75, 1, 0.0004294, 2.67695},
  {53, 1.8, -4, 0.00027408, 2.07738},
  {22, 3.2, -3, 0.00030761, 3.02031},
  {31, 0.65, 1, 0.0004098, 1.6794},
  {83, 0.75, -2, 0.00043106, 2.47129},
  {66, 1.8, 1, 0.00021903, -2.95967},
  {75, 1.8, 2, 0.0002457, -1.68294},
  {92, 0.75, -4, 0.00027509, 1.48693},
  {107, 0.75, 0, 0.00027696, -2.82077},
  {47, 0.75, 2, 0.0004145, -1.61942},
  {64, 1.8, -1, 0.00017582, 2.11095},
  {68, 1.8, -4, 0.00022675, -2.60381},
  {61, 1.8, -4, 0.00014917, -0.41046},
  {103, 1.8, -3, 0.00011536, -0.6991},
  {80, 1.8, 2, 0.00012881, 2.11023},
  {73, 1.8, -3, 0.0001238, -1.95396},
  {46, 0.75, -3, 0.00020275, -0.34453},
  {53, 1.8, 2, 0.00011139, -0.16439},
  {1, 1.35, -1, 0.39873, 1.40907},
  {1, 1.35, -4, 0.12756, 2.17541},
  {4, 0.65, -3, 0.32161, -0.92591},
  {4, 1.35, 2, 0.14537, -1.60011},
  {6, 0.65, -3, 0.059327, 0.57627},
  {5, 1.35, 0, 0.03129, 3.13407},
  {13, 0.65, 3, 0.018147, 0.65926},
  {18, 3.2, -2, 0.0092801, -2.73653},
  {7, 0.65, 2, 0.033895, 1.37084},
  {16, 1.35, 1, 0.0083219, -1.40526},
  {35, 0.75, -3, 0.010979, -0.26698},
  {21, 0.65, 2, 0.010127, -0.52035},
  {8, 0.65, -1, 0.010975, -1.59493},
  {18, 1.35, -4, 0.0047821, -2.4315},
  {36, 4.2, -2, 0.0051553, -1.21153},
  {12, 0.65, 0, 0.0033063, -2.37568},
  {23, 1.35, -2, 0.001659, 0.16738},
  {46, 0.75, -2, 0.0064236, 2.68621},
  {26, 1.35, 3, 0.0029467, 1.76051},
  {14, 0.65, -2, 0.0057471, 1.74211},
  {34, 0.75, 1, 0.00503, 1.61518},
  {32, 0.65, 2, 0.0040745, -1.86611},
  {19, 3.2, -1, 0.0031038, 0.85611},
  {27, 1.35, -1, 0.0026569, -2.3429},
  {38, 1.8, -4, 0.0029276, 2.47277},
  {9, 0.65, 2, 0.0030774, -1.31043},
  {52, 0.75, -2, 0.0039984, -2.85823},
  {40, 0.75, 1, 0.0034203, -1.75979},
  {48, 0.75, 2, 0.0036436, -0.55941},
  {43, 0.75, -2, 0.0033683, 2.4772},
  {11, 0.65, -3, 0.0029967, -3.10803},
  {23, 1.35, 1, 0.0029075, 0.25727},
  {37, 1.8, 0, 0.0013304, 1.79982},
  {62, 1.8, -2, 0.0012563, -0.76307},
  {28, 0.65, 2, 0.0014454, -0.80546},
  {51, 0.75, 0, 0.0022549, -0.03803},
  {56, 0.75, -2, 0.0015799, -2.40258},
  {49, 0.75, -3, 0.0011484, 1.01075},
  {46, 1.8, 0, 0.0010435, 1.50489},
  {10, 0.65, -1, 0.0011323, 2.89421},
  {42, 0.75, 3, 0.0010369, -1.92645},
  {25, 0.65, -2, 0.0019184, -0.79457},
  {31, 1.35, -2, 0.00058731, 2.60044},
  {53, 0.75, 2, 0.00079591, 1.80394},
  {16, 1.35, 3, 0.0019516, 2.81216},
  {59, 4.2, -4, 0.00036699, 1.89444},
  {37, 1.8, 2, 0.00039617, 1.70046},
  {63, 0.75, 1, 0.00062363, 0.77006},
  {29, 0.65, 3, 0.00056491, 1.33537},
  {77, 0.75, -2, 0.00061558, 1.39884},
  {23, 1.35, -4, 0.0026095, -3.11705},
  {79, 0.75, -1, 0.00043978, -0.43178},
  {33, 0.75, -2, 0.00044241, 3.1321},
  {50, 0.75, 3, 0.00046838, -2.95578},
  {44, 0.75, 3, 0.00039028, 0.53108},
  {59, 0.75, -1, 0.000329, -1.27732},
  {56, 1.8, 2, 0.00027623, 0.87511},
  {73, 0.75, -2, 0.00025291, -0.37493},
  {19, 1.35, 1, 0.002609, 0.77957},
  {65, 0.75, -1, 0.00024243, 0.87922},
  {60, 1.8, 2, 0.00016226, -2.785},
  {41, 0.75, -1, 0.00041338, -1.101},
  {76, 1.8, 1, 0.00013356, -0.32621},
  {69, 0.75, 0, 0.0001713, 2.64344},
  {83, 1.8, -3, 0.00011003, 0.29663},
  {1, 0.65, -2, 0.68093, 1.80789},
  {2, 0.65, 3, 0.081398, -0.17554},
  {4, 0.65, 0, 0.071908, 0.80558},
  {5, 1.35, 3, 0.012431, -2.12636},
  {6, 0.65, 0, 0.011031, -3.06758},
  {7, 0.65, -3, 0.0063513, 2.72255},
  {4, 1.35, -3, 0.0033615, -1.73165},
  {10, 0.65, -2, 0.0055537, 0.05997},
  {33, 0.75, -3, 0.0084671, 2.94434},
  {30, 0.65, -1, 0.0061652, -1.64104},
  {16, 0.65, -4, 0.0037092, -2.40143},
  {10, 1.35, 2, 0.002011, 1.80287},
  {17, 3.2, 0, 0.0015375, 1.98004},
  {20, 0.65, -4, 0.0029594, 0.63162},
  {28, 0.65, -3, 0.003557, -1.07699},
  {39, 1.8, -4, 0.002597, 2.55895},
  {33, 1.8, 2, 0.0017873, -1.52971},
  {42, 1.8, 0, 0.0018963, -0.42939},
  {24, 3.2, 0, 0.0012734, -2.61066},
  {8, 0.65, -2, 0.0013195, -2.00118},
  {19, 3.2, 2, 0.00086879, 1.98244},
  {35, 0.75, -1, 0.0018955, 1.79215},
  {39, 0.75, 0, 0.0022468, 1.53834},
  {44, 0.75, -4, 0.0019872, -1.17111},
  {26, 3.2, 1, 0.00075816, 0.42893},
  {11, 1.35, -4, 0.00082128, -0.81242},
  {62, 0.75, -3, 0.0010722, -1.26466},
  {31, 0.65, -4, 0.00096799, -1.13982},
  {18, 0.65, -4, 0.00068205, -2.86321},
  {25, 3.2, -1, 0.00039381, 1.96234},
  {37, 0.75, -4, 0.0010813, -0.07892},
  {15, 0.65, -2, 0.00052597, -1.84296},
  {48, 0.75, -4, 0.00071629, 1.17528},
  {70, 0.75, -1, 0.00079197, -2.6664},
  {78, 1.8, -1, 0.00042717, 0.70945},
  {65, 1.8, -2, 0.00042437, 0.59641},
  {22, 0.65, 3, 0.00052313, -0.97986},
  {50, 0.75, -1, 0.00050498, -1.23822},
  {53, 1.8, -4, 0.00035295, 0.00996},
  {13, 0.65, 3, 0.00034123, 0.25563},
  {80, 0.75, -4, 0.00053317, -1.49912},
  {42, 1.8, -2, 0.00027812, -2.38349},
  {69, 4.2, -4, 0.00020028, 0.07939},
  {26, 3.2, 2, 0.00019964, -2.59437},
  {46, 0.75, 3, 0.0003302, 3.06954},
  {89, 4.2, -1, 0.0001634, 1.79618},
  {64, 4.2, 3, 0.00014457, 0.41116},
  {74, 0.75, 1, 0.00032533, 2.42741},
  {63, 4.2, 1, 0.00013258, -1.27502},
  {72, 4.2, -3, 0.00012754, 2.82908},
  {52, 0.75, 0, 0.00026346, -2.81142},
  {33, 1.8, 0, 0.00018302, 0.95465},
  {60, 0.75, -2, 0.00025556, -2.87564},
  {12, 0.65, -1, 0.00014755, -0.18121},
  {23, 1.35, -3, 0.00017004, 0.0308},
  {56, 4.2, 2, 8.9428e-05, 1.12857},
  {92, 4.2, -3, 9.1677e-05, 0.64317},
  {86, 4.2, 0, 9.4679e-05, -0.69755},
  {77, 0.75, 2, 0.00019316, 0.17097},
  {0, 2.5, -2, 0.70555, 1.8273},
  {2, 0.65, 1, 0.040101, -1.72955},
  {10, 0.65, -2, 0.066538, 0.38558},
  {3, 1.35, -4, 0.030848, -2.67756},
  {13, 1.35, -1, 0.020999, -2.40864},
  {19, 1.35, -3, 0.028345, -0.18563},
  {18, 3.2, 3, 0.009761, 1.57575},
  {4, 0.65, 0, 0.027942, -0.63808},
  {22, 1.35, 0, 0.021166, -0.18955},
  {8, 1.35, -2, 0.012818, -2.2599},
  {25, 0.65, -1, 0.018478, -3.10425},
  {9, 0.65, 2, 0.0095757, 0.55612},
  {5, 0.65, -3, 0.023494, 2.59836},
  {16, 0.65, -3, 0.014239, 1.95374},
  {31, 1.35, 0, 0.010223, -0.75228},
  {19, 1.35, 0, 0.0072343, 0.15925},
  {39, 1.8, -1, 0.0091017, 1.96531},
  {23, 1.35, 2, 0.007048, -0.13031},
  {11, 0.65, -1, 0.014368, 2.37256},
  {31, 1.35, 3, 0.0055973, 0.33933},
  {28, 1.35, -2, 0.0049664, -0.46619},
  {40, 1.8, -3, 0.00471, -1.40058},
  {6, 0.65, 0, 0.0068738, -2.57307},
  {34, 0.75, -2, 0.0062328, -0.57296},
  {15, 0.65, 1, 0.0031202, 0.04064},
  {43, 0.75, -1, 0.0062314, 2.8187},
  {21, 0.65, -3, 0.0050859, 1.87023},
  {37, 1.8, 1, 0.0029178, -2.77267},
  {27, 0.65, 3, 0.0030917, 0.94758},
  {56, 4.2, 0, 0.0015077, -2.89864},
  {45, 4.2, 3, 0.0024432, 2.89649},
  {37, 1.8, 3, 0.00167, -1.25072},
  {64, 0.75, -3, 0.0034384, 1.20541},
  {13, 1.35, 3, 0.0026388, 2.94989},
  {50, 0.75, -1, 0.003142, 0.38959},
  {48, 0.75, 3, 0.0036071, 0.60573},
  {32, 1.35, -2, 0.0015418, -2.54506},
  {57, 0.75, -4, 0.0020736, 3.09185},
  {7, 0.65, 3, 0.001324, -1.79865},
  {46, 1.8, -2, 0.0013507, -2.49955},
  {54, 1.8, -1, 0.0015675, 2.99113},
  {36, 0.75, -2, 0.0014482, 1.39281},
  {63, 1.8, 3, 0.0013367, -3.10992},
  {70, 1.8, 0, 0.0010871, 1.10506},
  {54, 0.75, -4, 0.0013064, 0.72172},
  {45, 1.8, 2, 0.0011917, 3.10856},
  {29, 0.65, 3, 0.0010853, 1.09504},
  {66, 0.75, -1, 0.0009973, -0.21246},
  {77, 1.8, 0, 0.00053663, 3.09412},
  {60, 4.2, 1, 0.0003012, -0.93067},
  {41, 0.75, 1, 0.00096454, 0.7961},
  {23, 1.35, -2, 0.00051562, 3.04075},
  {60, 0.75, -3, 0.00085209, -1.72546},
  {34, 1.8, 1, 0.00072348, 0.63403},
  {13, 1.35, -3, 0.0044793, -2.02877},
  {83, 1.8, -1, 0.00035325, -2.61158},
  {52, 1.8, 2, 0.00037911, 2.65351},
  {68, 0.75, 3, 0.00042909, -0.33077},
  {17, 0.65, 1, 0.00076923, 2.28083},
  {50, 1.8, -4, 0.00018648, -0.17282},
  {75, 0.75, -3, 0.00037948, 2.7226},
  {82, 1.8, -3, 0.00019998, -0.33164},
  {96, 1.8, -1, 0.00019723, -1.46107},
  {70, 1.8, -2, 0.00023687, 1.72104},
  {47, 1.8, 0, 0.0002519, 2.50073},
  {59, 4.2, -2, 0.00021999, -1.04859},
  {72, 1.8, 3, 0.00018977, -1.48314},
  {77, 0.75, -4, 0.00025548, -2.87327},
  {87, 1.8, 3, 0.00015361, 0.41363},
  {49, 4.2, -3, 0.00015935, -1.36945},
  {73, 0.75, -1, 0.00019241, -2.37214},
  {0, 2.0, -4, 0.69027, -2.95318},
  {3, 1.35, 1, 0.16858, -2.37685},
  {5, 0.65, 2, 0.11474, 3.11414},
  {4, 0.65, -2, 0.076635, -2.55693},
  {6, 0.65, -4, 0.058606, -0.17179},
  {3, 1.35, -4, 0.035709, 0.32534},
  {12, 1.35, 2, 0.017809, -1.13622},
  {7, 1.35, -1, 0.050294, 1.0419},
  {9, 0.65, -3, 0.028321, -1.20465},
  {18, 0.65, 3, 0.010245, 0.20645},
  {12, 1.35, -1, 0.0097891, -1.76497},
  {12, 1.35, -3, 0.011399, 1.05662},
  {19, 1.35, -1, 0.0056972, 2.95502},
  {31, 1.35, 3, 0.0045461, -0.12942},
  {26, 1.35, 3, 0.0042523, 1.70039},
  {8, 0.65, 1, 0.03774, -1.80369},
  {15, 0.65, 2, 0.016737, -1.3836},
  {20, 0.65, 2, 0.0038308, 2.0406},
  {10, 0.65, 2, 0.007526, 1.48623},
  {27, 1.35, 0, 0.001382, 0.11634},
  {17, 0.65, -2, 0.0047944, -1.2009},
  {21, 0.65, -2, 0.0030076, -2.77194},
  {22, 0.65, 2, 0.0013513, -2.21084},
  {35, 1.8, 2, 0.00094505, 1.93709},
  {40, 4.2, -4, 0.0006392, 0.57117},
  {29, 1.35, 2, 0.0012142, -0.08903},
  {32, 3.2, -1, 0.00062571, 2.84253},
  {14, 0.65, -3, 0.017254, -2.45881},
  {23, 0.65, -2, 0.0007457, 0.38067},
  {30, 3.2, -3, 0.00028533, -0.89595},
  {57, 4.2, -4, 0.00023547, 0.25387},
  {36, 4.2, 0, 0.000203, 2.24649},
  {16, 0.65, 0, 0.0051336, 1.10798},
  {42, 0.75, -2, 0.00045378, 1.27152},
  {71, 4.2, -4, 0.0001742, 0.15358},
  {50, 0.75, 1, 0.00042359, -1.33882},
  {25, 0.65, 1, 0.00048653, 0.9334},
  {47, 0.75, 3, 0.00032772, -1.56409},
  {42, 1.8, 2, 0.00020582, 2.43736},
  {31, 3.2, -2, 0.00013398, 0.08133},
  {125, 1.8, 3, 0.00021986, -0.26389},
  {86, 4.2, -4, 0.00012417, 0.16043},
  {33, 0.75, 3, 0.00038225, 0.54284},
  {103, 4.2, -4, 0.00010863, 0.16183},
  {45, 0.75, -3, 0.00022886, 1.42058},
  {53, 1.8, 2, 0.00014328, -0.35733},
  {3, 0.65, 0, 0.38932, -0.30013},
  {5, 0.65, -2, 0.24465, 1.70432},
  {0, 1.0, -4, 0.12584, 1.56925},
  {5, 1.35, 1, 0.082429, -2.28957},
  {14, 0.65, -3, 0.05002, 0.90752},
  {9, 3.2, 0, 0.025403, 0.5002},
  {8, 0.65, -3, 0.041895, -1.91733},
  {2, 0.65, -1, 0.025848, 2.20491},
  {5, 1.35, 3, 0.025689, -0.97429},
  {10, 0.65, -3, 0.024241, 1.2807},
  {9, 1.35, 2, 0.015723, 1.50404},
  {20, 3.2, 0, 0.0058706, 3.10112},
  {17, 1.35, -4, 0.0094735, -1.66056},
  {26, 3.2, -4, 0.0057668, -1.49966},
  {13, 1.35, 3, 0.0070991, 2.82609},
  {20, 0.65, -2, 0.010478, 1.16888},
  {39, 4.2, -4, 0.0036752, -1.55784},
  {22, 0.65, -4, 0.0089323, -2.288},
  {30, 0.65, -1, 0.0063109, 1.55032},
  {54, 4.2, -4, 0.0026288, -1.57909},
  {16, 1.35, -1, 0.0032689, -1.64601},
  {70, 4.2, -4, 0.0020317, -1.55358},
  {23, 3.2, -1, 0.0028748, 0.58268},
  {16, 3.2, 2, 0.0017647, 2.78158},
  {86, 4.2, -4, 0.0016662, -1.5763},
  {11, 0.65, -2, 0.0038467, -1.07793},
  {103, 4.2, -4, 0.001391, -1.58344},
  {40, 1.8, -1, 0.0017568, 0.42854},
  {31, 1.35, -4, 0.0024932, -1.78005},
  {26, 0.65, 0, 0.0033755, 2.64101},
  {119, 4.2, -4, 0.0012296, -1.58806},
  {26, 3.2, -2, 0.0011844, -2.30436},
  {47, 1.8, -4, 0.001646, -1.65654},
  {35, 0.75, -4, 0.0018727, -1.8973},
  {62, 1.8, -4, 0.0018256, -1.57867},
  {44, 1.8, 0, 0.0012751, -0.29512},
  {78, 1.8, -4, 0.0013639, -1.59548},
  {19, 0.65, 3, 0.002049, -3.03674},
  {29, 0.65, 2, 0.0014825, 2.07685},
  {94, 1.8, -4, 0.0011055, -1.62418},
  {51, 4.2, 0, 0.0003855, -2.28795},
  {32, 0.65, 1, 0.00092314, 0.1437},
  {127, 1.8, -4, 0.00084743, -1.54427},
  {111, 1.8, -4, 0.00097443, -1.51192},
  {24, 0.65, 2, 0.0011123, 2.74765},
  {43, 0.75, 3, 0.0011089, 1.09081},
  {47, 0.75, 0, 0.00074655, -2.31555},
  {21, 3.2, 1, 0.00039979, -1.73467},
  {39, 1.8, 2, 0.00036452, -1.10877},
  {66, 4.2, 0, 0.00024614, -1.82483},
  {66, 4.2, 3, 0.00026765, -0.03119},
  {63, 4.2, -3, 0.00027358, -3.09807},
  {34, 0.75, 2, 0.00065076, 1.05175},
  {98, 0.75, -4, 0.00060854, -1.50816},
  {37, 1.8, -2, 0.00036462, -0.14526},
  {54, 4.2, 3, 0.00017236, 0.3165},
  {82, 4.2, -3, 0.00017776, -3.03514},
  {81, 4.2, 0, 0.00016296, -1.55939},
  {81, 4.2, 3, 0.00019678, -0.11287},
  {120, 1.8, -1, 0.00020195, 2.65259},
  {107, 4.2, 3, 0.00013167, 1.03346},
  {113, 4.2, -3, 0.00013898, 2.56893},
  {106, 4.2, 0, 0.0001058, -0.92218},
  {96, 0.75, 2, 0.00028405, -1.06541},
  {58, 1.8, 0, 0.00018302, -2.32342},
  {33, 0.75, -1, 0.00038302, 1.46092},
  {45, 1.8, -2, 0.0001395, -3.09637},
  {91, 1.8, -3, 0.00014946, 2.66834},
  {50, 0.75, -2, 0.00021333, 1.60815},
  {116, 1.8, 0, 0.00015292, -2.81658},
  {124, 0.75, -4, 0.00023058, -1.46385},
  {74, 1.8, -3, 0.0001605, 2.63442},
  {92, 1.8, 0, 0.00014081, -1.36247},
  {48, 4.2, 1, 0.00012776, -2.39091},
  {103, 4.2, -3, 8.4124e-05, 2.07758},
  {117, 4.2, 3, 8.1e-05, 0.84842},
  {13, 1.35, 0, 8.7071e-05, 0.62256},
  {96, 1.8, -2, 0.00013024, -2.10445},
  {90, 1.8, 3, 0.00010945, 0.67956},
  {74, 1.8, 0, 9.4813e-05, -1.5348},
  {112, 0.75, 0, 0.00014687, -0.89011},
  {55, 1.8, -3, 9.9932e-05, 2.57003},
  {2, 0.65, -3, 0.11049, -0.86794},
  {22, 0.65, 0, 0.16268, 0.8683},
  {36, 0.75, 2, 0.21998, -1.18556},
  {2, 3.2, 0, 0.024816, 2.52672},
  {34, 0.75, 0, 0.15707, 0.24905},
  {24, 0.65, 3, 0.10712, 0.12232},
  {39, 1.8, -2, 0.093486, 3.10394},
  {20, 1.35, -4, 0.05568, 1.25839},
  {4, 0.65, 3, 0.043644, 0.48296},
  {32, 0.65, -1, 0.10799, -2.04274},
  {8, 0.65, -4, 0.054043, 3.0774},
  {19, 1.35, 0, 0.044824, 1.92616},
  {30, 0.65, -4, 0.080984, -1.30104},
  {26, 1.35, 0, 0.05474, -0.36054},
  {10, 0.65, -4, 0.042078, -0.68868},
  {42, 0.75, -2, 0.093189, 0.99475},
  {28, 0.65, 2, 0.052684, -1.90992},
  {12, 0.65, -3, 0.033895, -0.03705},
  {42, 4.2, 3, 0.0255, -2.45504},
  {16, 1.35, -4, 0.035949, 1.91911},
  {35, 0.75, -3, 0.036883, 1.19333},
  {39, 1.8, 1, 0.024397, 2.70607},
  {15, 0.65, 0, 0.026031, 1.7342},
  {7, 0.65, -2, 0.01371, 0.61939},
  {49, 0.75, 1, 0.026945, 2.64097},
  {18, 3.2, 3, 0.013333, -0.97627},
  {96, 0.75, -3, 0.02759, -2.55405},
  {104, 0.75, -1, 0.025688, 1.256},
  {27, 0.65, -4, 0.021439, -0.36434},
  {118, 4.2, -4, 0.0086992, -2.35991},
  {0, 1.5, 2, 0.0065421, 1.31361},
  {18, 3.2, -2, 0.0070612, -1.72735},
  {44, 1.8, 0, 0.01623, 0.5148},
  {40, 4.2, -4, 0.010863, 1.22995},
  {33, 0.75, -4, 0.028041, -0.08821},
  {116, 1.8, -1, 0.013494, 2.70191},
  {99, 1.8, -1, 0.013125, 1.46393},
  {52, 1.8, -1, 0.0059229, 2.22746},
  {48, 1.8, -2, 0.0099771, 2.53235},
  {29, 0.65, -1, 0.011383, 1.9825},
  {106, 0.75, -2, 0.015779, 0.47181},
  {56, 1.8, -4, 0.007305, -1.91936},
  {58, 4.2, 0, 0.0064338, -1.99142},
  {11, 3.2, 0, 0.00292, -1.55899},
  {24, 1.35, -3, 0.0084577, -0.06487},
  {102, 1.8, 2, 0.0086632, 0.45609},
  {122, 0.75, -1, 0.010993, 0.28837},
  {117, 1.8, -3, 0.0083501, 0.63653},
  {5, 0.65, -3, 0.0033959, -0.80905},
  {117, 1.8, 2, 0.0065173, 1.63291},
  {44, 4.2, 2, 0.0052855, -2.81103},
  {31, 0.65, 1, 0.0090337, 1.2185},
  {99, 0.75, 3, 0.0085282, 2.20396},
  {52, 4.2, 3, 0.0031653, 1.6705},
  {37, 0.75, -1, 0.03019, 1.25958},
  {89, 1.8, -3, 0.0048703, 1.80926},
  {13, 0.65, 1, 0.0038715, -0.58891},
  {122, 1.8, 2, 0.0039885, -2.62911},
  {102, 0.75, -1, 0.0071359, -1.31537},
  {110, 1.8, -4, 0.0027809, 0.79284},
  {60, 0.75, 0, 0.0079964, 1.72115},
  {111, 1.8, -1, 0.0030329, 0.94611},
  {113, 1.8, 2, 0.0040874, 0.01186},
  {70, 4.2, 0, 0.0022106, 2.4382},
  {54, 0.75, -2, 0.0063021, -0.55932},
  {76, 1.8, 3, 0.0029352, 3.00286},
  {79, 0.75, -2, 0.0048178, -1.41696},
  {67, 4.2, -4, 0.0019624, 2.34867},
  {84, 0.75, -4, 0.0043078, 2.93642},
  {125, 1.8, 0, 0.0027937, 2.12185},
  {66, 0.75, -2, 0.0040089, 1.47213},
  {95, 0.75, -1, 0.0043588, 2.1265},
  {6, 0.65, 2, 0.0013519, -0.8987},
  {119, 1.8, 0, 0.0027984, -0.60338},
  {113, 1.8, -3, 0.0030763, 2.56548},
  {46, 0.75, -3, 0.0071715, -1.42231},
  {107, 1.8, 1, 0.0026152, -0.54798},
  {10, 1.35, 2, 0.0015205, -2.45898},
  {89, 1.8, 3, 0.001514, 2.4528},
  {59, 0.75, -4, 0.0025188, -2.01628},
  {77, 1.8, -1, 0.0017541, 3.04569},
  {97, 1.8, 1, 0.0020599, 1.55382},
  {107, 1.8, 3, 0.0017858, -2.91846},
  {81, 0.75, -4, 0.0019044, -0.9831},
  {127, 0.75, -4, 0.0024305, -0.54391},
  {70, 4.2, 2, 0.00078876, 1.01579},
  {47, 0.75, 1, 0.0034927, -1.10863},
  {63, 1.8, -2, 0.0011488, -2.88799},
  {24, 1.35, -1, 0.0014596, 0.67962},
  {111, 1.8, 1, 0.0016007, -2.68177},
  {71, 1.8, -2, 0.00089377, 0.57537},
  {102, 1.8, -4, 0.0011394, 1.92711},
  {92, 1.8, -3, 0.0012229, -1.32822},
  {74, 4.2, 1, 0.00054454, 0.42528},
  {50, 1.8, -4, 0.00081718, 1.07366},
  {17, 1.35, 1, 0.0006643, 0.55066},
  {85, 1.8, 1, 0.00083324, 3.02938},
  {87, 1.8, -1, 0.00079125, 2.85118},
  {123, 1.8, -3, 0.00084661, -2.16915},
  {68, 4.2, 3, 0.00041607, -0.26841},
  {128, 1.8, 1, 0.00093052, 0.68378},
  {80, 0.75, 1, 0.00098762, -1.00115},
  {76, 1.8, -3, 0.0005526, 1.82421},
  {44, 0.75, -3, 0.005593, 1.14306},
  {117, 4.2, 3, 0.00052956, 0.77419},
  {2, 0.65, 0, 0.33688, -2.79735},
  {4, 1.35, -4, 0.069608, -2.87345},
  {16, 0.65, 1, 0.15399, 2.95459},
  {5, 1.35, 1, 0.055484, -0.83932},
  {18, 0.65, 2, 0.1051, -1.89956},
  {14, 0.65, 1, 0.074804, 0.36978},
  {12, 0.65, 3, 0.069702, 2.29501},
  {5, 1.35, -1, 0.028358, 1.84792},
  {31, 1.35, -1, 0.041941, 2.27439},
  {20, 0.65, 2, 0.052915, 1.39167},
  {9, 1.35, -3, 0.019007, -0.15441},
  {1, 0.65, -4, 0.012807, 0.613},
  {26, 3.2, 0, 0.018716, -2.6573},
  {14, 1.35, -2, 0.028863, 2.99229},
  {9, 1.35, 0, 0.016374, -2.06448},
  {25, 3.2, -4, 0.012342, -2.96279},
  {37, 4.2, 0, 0.013278, 2.08363},
  {22, 0.65, 2, 0.024077, -1.35147},
  {9, 1.35, 3, 0.018856, -1.39522},
  {31, 1.35, 2, 0.015419, 2.25421},
  {17, 0.65, -2, 0.082717, -2.83976},
  {32, 3.2, -3, 0.0085688, 1.05407},
  {6, 0.65, -4, 0.0091299, 0.60855},
  {40, 4.2, -4, 0.0049113, 1.93004},
  {35, 4.2, 1, 0.0057211, 0.79188},
  {50, 4.2, 0, 0.0042733, 1.99795},
  {21, 0.65, -2, 0.0034847, 1.70691},
  {26, 1.35, -2, 0.0052417, 2.36732},
  {14, 1.35, -4, 0.046451, 1.44241},
  {25, 1.35, 2, 0.003102, 1.465},
  {60, 4.2, 0, 0.0034149, -2.82842},
  {38, 1.8, -2, 0.0031647, 1.32794},
  {50, 1.8, -4, 0.0049797, 1.17513},
  {78, 4.2, 0, 0.0025953, 2.57465},
  {29, 0.65, 2, 0.0022487, -1.71251},
  {7, 0.65, 1, 0.0031449, 1.37496},
  {57, 4.2, -4, 0.0021277, -2.5044},
  {45, 1.8, -1, 0.0037652, 0.18771},
  {43, 1.8, 3, 0.0027142, 0.26026},
  {55, 4.2, -1, 0.0018967, -3.09107},
  {42, 0.75, -2, 0.003712, -0.32055},
  {53, 4.2, 1, 0.0016336, -1.12167},
  {38, 1.8, 2, 0.0027431, 0.49288},
  {66, 0.75, 0, 0.0030847, 1.70942},
  {11, 0.65, -1, 0.010347, -3.04077},
  {19, 0.65, -2, 0.0081279, -1.31925},
  {77, 1.8, -4, 0.0019908, 2.28054},
  {60, 4.2, 3, 0.0011227, 2.83129},
  {103, 4.2, 0, 0.0010816, 2.69447},
  {84, 1.8, 0, 0.0023437, -2.12701},
  {83, 1.8, -4, 0.0014322, -2.38785},
  {33, 1.8, -4, 0.00243, 0.43469},
  {118, 4.2, 0, 0.00081085, 3.13341},
  {61, 4.2, -3, 0.00080829, 0.24881},
  {48, 1.8, 3, 0.00098662, -1.07075},
  {70, 1.8, 1, 0.0013423, -0.91371},
  {36, 0.75, -4, 0.0032579, 2.33416},
  {49, 1.8, -2, 0.00079042, 2.88745},
  {63, 1.8, 1, 0.0011544, 1.33009},
  {73, 4.2, 3, 0.00064026, -2.28206},
  {101, 4.2, -4, 0.00049682, 2.07313},
  {44, 1.8, 1, 0.0011032, 1.64823},
  {87, 1.8, -4, 0.00086855, -1.41204},
  {70, 1.8, -3, 0.00068948, -0.31827},
  {78, 4.2, -1, 0.0004639, -1.61731},
  {54, 1.8, -3, 0.0008746, -1.37905},
  {23, 0.65, -1, 0.00639, 0.28788},
  {95, 1.8, 0, 0.00080564, 2.30512},
  {81, 4.2, 1, 0.00041865, -2.2033},
  {116, 4.2, -4, 0.00032027, 3.02111},
  {127, 1.8, 0, 0.0005557, -3.06996},
  {89, 1.8, 0, 0.00052949, -2.50844},
  {54, 1.8, 2, 0.00080907, 2.30098},
  {111, 1.8, 0, 0.00050945, -3.08488},
  {92, 1.8, -4, 0.00036462, 0.24611},
  {41, 0.75, 0, 0.0021579, -0.91338},
  {65, 4.2, -2, 0.00030993, 1.8519},
  {80, 0.75, -4, 0.001146, 2.91057},
  {73, 0.75, -2, 0.00094505, -2.3649},
  {73, 1.8, 2, 0.00053164, 3.02765},
  {66, 4.2, -4, 0.00025883, 1.94388},
  {47, 4.2, 2, 0.00042958, -0.46702},
  {128, 4.2, -4, 0.00023881, 3.10041},
  {82, 4.2, 2, 0.00022209, -0.03991},
  {96, 1.8, -4, 0.0003077, 1.17497},
  {79, 4.2, -2, 0.00018297, -0.04982},
  {99, 4.2, -1, 0.00015656, -2.05341},
  {59, 1.8, 2, 0.00028078, -0.54},
  {34, 1.8, -1, 0.001014, 2.81665},
  {94, 4.2, 1, 0.00012272, 0.04489},
  {57, 1.8, -2, 0.00025702, 0.05052},
  {108, 1.8, -4, 0.00018643, 2.9355},
  {86, 1.8, -1, 0.00028127, -1.95925},
  {124, 0.75, 0, 0.000225, -3.06657},
  {106, 1.8, -1, 0.000164, -0.06632},
  {90, 0.75, 3, 0.00028869, 1.12518},
  {116, 4.2, 1, 7.6616e-05, 1.26376},
  {118, 4.2, -1, 7.6397e-05, -1.26852},
  {28, 0.65, -4, 0.0052617, -2.80914},
  {66, 1.8, 2, 0.00018133, -1.79639},
  {102, 4.2, 3, 6.8107e-05, -2.82728},
  {1, 1.35, 2, 0.31318, -2.3216},
  {2, 1.35, -2, 0.096777, -1.77831},
  {7, 1.35, 3, 0.096062, 1.49211},
  {5, 1.35, -1, 0.085183, 2.51253},
  {4, 0.65, 2, 0.080305, 1.11094},
  {10, 0.65, -3, 0.10317, -0.11418},
  {24, 0.65, 2, 0.092695, -0.08604},
  {12, 0.65, -1, 0.046562, 1.55619},
  {33, 0.75, -3, 0.085749, -1.46837},
  {22, 1.35, -4, 0.042639, 1.28439},
  {46, 0.75, -1, 0.074612, -3.08226},
  {51, 0.75, -3, 0.07616, -1.58125},
  {40, 0.75, 2, 0.062727, 0.88347},
  {50, 0.75, 1, 0.060088, -1.71034},
  {44, 4.2, -4, 0.024995, 2.95521},
  {7, 1.35, -3, 0.017683, -1.85478},
  {55, 0.75, 1, 0.06276, 0.28747},
  {25, 0.65, -1, 0.036864, -0.69944},
  {28, 0.65, -1, 0.034704, -2.38698},
  {56, 1.8, -4, 0.027212, -1.2584},
  {20, 0.65, -1, 0.033687, 1.94874},
  {9, 0.65, 1, 0.02403, -0.97697},
  {18, 0.65, 2, 0.027909, -2.41301},
  {13, 0.65, 3, 0.030633, -2.10549},
  {35, 0.75, -3, 0.035116, 1.29357},
  {48, 0.75, 0, 0.038017, 1.15965},
  {32, 0.65, 1, 0.02696, 1.49021},
  {39, 0.75, -2, 0.013632, -2.96525},
  {3, 1.35, -4, 0.0090886, 2.74252},
  {72, 0.75, -2, 0.036619, -0.5056},
  {53, 0.75, 1, 0.027898, -2.05402},
  {62, 4.2, 2, 0.011794, 2.72076},
  {43, 0.75, 1, 0.019593, 0.14057},
  {16, 0.65, 1, 0.0084394, -0.79998},
  {36, 0.75, 2, 0.014317, -0.79214},
  {16, 3.2, -2, 0.0067526, 1.60419},
  {60, 4.2, -3, 0.010194, -2.11141},
  {47, 0.75, -4, 0.01638, 1.31128},
  {70, 0.75, -1, 0.022106, -2.30638},
  {26, 0.65, 2, 0.014961, 1.23593},
  {29, 0.65, 2, 0.010819, -0.49824},
  {65, 4.2, 0, 0.0062034, 2.94154},
  {31, 0.65, -2, 0.010935, 0.0338},
  {61, 1.8, 3, 0.0091128, 1.24493},
  {75, 1.8, 0, 0.0077777, 2.21168},
  {43, 1.8, -2, 0.0071732, -0.62981},
  {7, 1.35, 0, 0.0039054, 0.24809},
  {63, 1.8, -2, 0.0070187, 2.29558},
  {22, 1.35, -2, 0.0046372, -1.79902},
  {70, 4.2, 3, 0.0044822, -2.1696},
  {78, 4.2, -3, 0.0034133, 1.73853},
  {45, 0.75, 2, 0.010474, 3.10421},
  {11, 0.65, 2, 0.018497, 1.21531},
  {14, 0.65, 1, 0.010863, -1.57956},
  {37, 0.75, -1, 0.016914, -1.95846},
  {27, 0.65, -4, 0.010718, 0.47453},
  {20, 1.35, 3, 0.004551, 2.95923},
  {70, 4.2, -4, 0.0034322, -3.06919},
  {34, 0.75, 1, 0.0043352, 2.2613},
  {79, 0.75, 2, 0.0060803, -1.15609},
  {60, 4.2, -1, 0.0022072, -1.52499},
  {52, 0.75, -1, 0.0059434, 0.9384},
  {41, 0.75, 0, 0.013507, -2.72112},
  {64, 4.2, 1, 0.0010081, -1.07671},
  {80, 0.75, -1, 0.0033332, 0.43273},
  {22, 1.35, 1, 0.0017579, -1.09236},
  {38, 0.75, 3, 0.0043835, -2.79543},
  {66, 0.75, -4, 0.0052029, 0.73771},
  {30, 0.65, -4, 0.0018294, 2.05161},
  {68, 0.75, -1, 0.0029258, -2.08784},
  {84, 0.75, -1, 0.0018386, -1.63203},
  {83, 1.8, 2, 0.0012265, -2.70866},
  {56, 1.8, -2, 0.0011772, -1.40486},
  {75, 1.8, -2, 0.0011195, -0.3792},
  {16, 1.35, -4, 0.0056704, -1.50435},
  {57, 0.75, 2, 0.0014181, -0.74132},
  {49, 0.75, -3, 0.017419, 0.47611},
  {86, 0.75, -2, 0.00095071, -0.31288},
  {63, 1.8, -4, 0.00093954, 2.70189},
  {78, 1.8, -4, 0.0004268, -0.97612},
  {92, 4.2, -1, 0.00021173, -0.94774},
  {100, 4.2, -1, 0.00019048, 3.04269},
  {82, 0.75, -1, 0.00044467, 0.42077},
  {84, 1.8, 3, 0.00027973, -1.94155},
  {108, 4.2, -1, 0.00011254, 0.55761},
  {0, 1.0, 0, 0.57683, 0.07353},
  {5, 1.35, -4, 0.16842, 3.07925},
  {2, 0.65, -4, 0.10235, -2.1985},
  {14, 0.65, -4, 0.17324, 2.13187},
  {10, 0.65, 0, 0.048005, -2.3992},
  {4, 1.35, 1, 0.030263, 0.0704},
  {9, 1.35, -3, 0.080311, -2.00252},
  {16, 0.65, -4, 0.11019, -1.57853},
  {20, 0.65, -4, 0.1118, 1.85373},
  {12, 0.65, 0, 0.052352, -2.7786},
  {6, 1.35, -1, 0.068506, -2.88049},
  {18, 0.65, -3, 0.052694, 2.73491},
  {22, 0.65, -1, 0.061676, -2.93267},
  {15, 0.65, 0, 0.038744, -1.68761},
  {28, 0.65, 2, 0.044843, -2.46787},
  {26, 0.65, -2, 0.041579, -1.28769},
  {11, 0.65, 3, 0.059013, -0.81798},
  {35, 4.2, 0, 0.0148, -2.92049},
  {35, 4.2, 2, 0.017443, -0.11897},
  {19, 3.2, 0, 0.016886, 2.92657},
  {13, 0.65, -2, 0.033132, -2.11173},
  {29, 3.2, -3, 0.01578, 2.37504},
  {50, 4.2, 0, 0.011067, -3.0131},
  {37, 1.8, -3, 0.01609, -0.53325},
  {42, 1.8, 2, 0.018254, 1.75464},
  {18, 1.35, 2, 0.014859, 2.46239},
  {42, 1.8, -3, 0.012544, 1.09756},
  {24, 1.35, 2, 0.01134, -2.18363},
  {66, 4.2, 0, 0.0082863, -3.0905},
  {7, 3.2, 3, 0.03389, 1.1273},
  {91, 4.2, 0, 0.0073684, -2.88511},
  {44, 0.75, 1, 0.01961, 0.47566},
  {31, 1.35, -1, 0.0095403, 1.21825},
  {109, 4.2, 0, 0.0062516, -2.99435},
  {7, 1.35, 1, 0.095397, 2.96786},
  {62, 0.75, 3, 0.013563, 0.94581},
  {56, 0.75, 1, 0.015577, 3.07458},
  {78, 4.2, 0, 0.0067488, -2.91425},
  {53, 0.75, -3, 0.013494, -1.70295},
  {122, 4.2, 0, 0.004838, -3.01974},
  {33, 4.2, 3, 0.0034554, 0.44573},
  {46, 0.75, -1, 0.0096678, -0.97774},
  {84, 4.2, -3, 0.0038928, -0.55676},
  {72, 1.8, 2, 0.0064461, -0.23641},
  {99, 1.8, 0, 0.0058592, -3.13708},
  {21, 0.65, 2, 0.0064653, -0.10061},
  {61, 1.8, -1, 0.0049702, 0.61925},
  {64, 0.75, 2, 0.0081838, -1.36402},
  {59, 0.75, -4, 0.0052434, -0.65412},
  {91, 1.8, 2, 0.0044292, 1.47486},
  {48, 0.75, 2, 0.0074315, -2.66297},
  {75, 4.2, -4, 0.0023157, 2.72959},
  {39, 1.8, 1, 0.0037139, 1.5887},
  {45, 1.8, -4, 0.0038773, 1.68436},
  {51, 0.75, -3, 0.0064066, 2.56007},
  {84, 4.2, 2, 0.0026276, -0.38375},
  {57, 0.75, -3, 0.0041134, -2.26595},
  {94, 1.8, -2, 0.0025244, -3.01823},
  {82, 4.2, 1, 0.0019008, 0.73242},
  {67, 0.75, 2, 0.0051152, 3.00882},
  {24, 1.35, -4, 0.0028422, -2.72082},
  {88, 0.75, -2, 0.0045771, 0.87465},
  {32, 3.2, -4, 0.0014858, 2.17175},
  {38, 4.2, -2, 0.0017002, 0.63239},
  {102, 1.8, -1, 0.003184, 2.39693},
  {67, 1.8, -2, 0.0022353, 1.51189},
  {33, 1.8, 1, 0.001778, 2.88175},
  {76, 1.8, 2, 0.002464, 2.56197},
  {6, 3.2, -2, 0.040496, 1.09714},
  {98, 4.2, 2, 0.0016562, 2.17068},
  {71, 0.75, -2, 0.0029898, 2.68583},
  {52, 1.8, 2, 0.0018089, 0.34863},
  {107, 4.2, 1, 0.0014197, 2.47754},
  {128, 1.8, 0, 0.0028267, -2.89596},
  {89, 4.2, -4, 0.001145, 2.28757},
  {111, 1.8, -3, 0.0014237, 1.74307},
  {116, 1.8, 0, 0.0017575, -2.99504},
  {104, 1.8, 2, 0.0019075, -1.82277},
  {27, 0.65, 1, 0.0035982, 1.33114},
  {79, 4.2, -2, 0.0008532, -1.37218},
  {84, 4.2, 3, 0.00081689, 0.218},
  {49, 0.75, -2, 0.0017748, -2.19267},
  {96, 4.2, -3, 0.0010103, 2.50894},
  {75, 1.8, -1, 0.001232, -1.96414},
  {106, 1.8, -3, 0.0010145, 0.52529},
  {86, 0.75, 0, 0.0023101, -2.91765},
  {40, 1.8, 3, 0.0032175, 1.19377},
  {119, 1.8, 2, 0.00075091, -1.17808},
  {55, 0.75, -4, 0.0015709, 2.93436},
  {101, 1.8, -4, 0.00087212, 1.81849},
  {58, 0.75, 0, 0.0032797, 0.79599},
  {66, 4.2, -4, 0.000756, 2.73824},
  {124, 0.75, 3, 0.0010679, -1.41395},
  {111, 4.2, 3, 0.00046735, 0.34073},
  {109, 4.2, -1, 0.00049953, -1.28688},
  {24, 1.35, -1, 0.00045191, 1.25844},
  {117, 0.75, -3, 0.00093567, -2.48898},
  {74, 4.2, -3, 0.00037527, 2.71739},
  {60, 0.75, 1, 0.0029711, 1.30426},
  {54, 0.75, 0, 0.00084173, -0.69198},
  {39, 4.2, -1, 0.0001543, -2.99639},
  {74, 4.2, 1, 0.0004395, 3.1407},
  {93, 4.2, -1, 0.00028799, -1.23946},
  {117, 4.2, 1, 0.00029947, -1.81374},
  {102, 4.2, -2, 0.00026935, -1.71538},
  {0, 3.0, 0, 0.70749, 0.50439},
  {5, 1.35, -4, 0.14773, 2.25929},
  {5, 1.35, 0, 0.15554, -0.87888},
  {9, 0.65, -3, 0.19863, 2.29102},
  {5, 3.2, -2, 0.070787, -1.31915},
  {5, 1.35, 2, 0.076401, 1.88865},
  {10, 0.65, 0, 0.021958, 0.22812},
  {12, 1.35, -2, 0.02335, 2.61987},
  {20, 1.35, -1, 0.033141, 1.93579},
  {7, 0.65, -3, 0.12325, 0.32581},
  {21, 0.65, 3, 0.057204, 2.88731},
  {13, 1.35, 3, 0.0089725, 2.22419},
  {17, 1.35, -1, 0.015302, -1.38444},
  {28, 1.35, 3, 0.022754, 1.52893},
  {24, 1.35, -3, 0.020091, 1.84295},
  {17, 3.2, -4, 0.018122, 2.14987},
  {14, 1.35, 0, 0.013996, 1.5767},
  {2, 0.65, -2, 0.10028, 0.80552},
  {26, 1.35, 1, 0.011084, -1.6043},
  {22, 1.35, 0, 0.019356, 0.80213},
  {40, 1.8, -2, 0.0092552, -1.36606},
  {36, 0.75, 2, 0.011745, 2.25268},
  {31, 0.65, -3, 0.012481, 0.78735},
  {16, 1.35, 2, 0.013233, -1.17364},
  {33, 1.8, 1, 0.0042289, 0.23731},
  {44, 1.8, -4, 0.0043776, -0.05552},
  {8, 0.65, 0, 0.033617, -1.57939},
  {47, 1.8, -2, 0.0059472, 1.90912},
  {24, 1.35, 3, 0.010508, -1.49162},
  {52, 0.75, -4, 0.0071118, -2.39145},
  {36, 0.75, -2, 0.0063474, 1.44873},
  {44, 1.8, 0, 0.0041949, 1.79794},
  {28, 1.35, -1, 0.0029741, -0.75861},
  {55, 0.75, -2, 0.0059016, 0.54085},
  {19, 1.35, 2, 0.028914, 1.97066},
  {59, 0.75, -4, 0.0052361, 1.92865},
  {40, 1.8, 1, 0.0026973, 2.58668},
  {106, 1.8, -1, 0.0028459, 0.78911},
  {73, 0.75, -1, 0.00377, -0.33307},
  {33, 0.75, -4, 0.0031041, -1.9458},
  {42, 4.2, -3, 0.0019326, 3.05204},
  {62, 1.8, -3, 0.0018965, -2.98299},
  {97, 0.75, -3, 0.0039169, -0.77183},
  {69, 0.75, -4, 0.0030028, -1.34818},
  {94, 1.8, 0, 0.0020293, -0.30961},
  {50, 0.75, -3, 0.0026228, 0.29407},
  {84, 1.8, 0, 0.0019205, -0.43591},
  {14, 3.2, -3, 0.0093693, -0.66715},
  {80, 1.8, -3, 0.0017003, -2.39407},
  {64, 0.75, 2, 0.0023054, -2.99961},
  {110, 0.75, 3, 0.0022936, -0.36436},
  {48, 4.2, 2, 0.0012193, 0.1161},
  {38, 1.8, 0, 0.0022076, -0.39449},
  {39, 1.8, 3, 0.0013039, 1.32706},
  {25, 1.35, -1, 0.0078294, -2.81227},
  {54, 0.75, 3, 0.0021637, -0.01591},
  {122, 4.2, -1, 0.00096744, -2.61642},
  {30, 0.65, 2, 0.0013922, 1.89113},
  {87, 0.75, -1, 0.0018163, 2.95091},
  {107, 1.8, -3, 0.001092, 2.78926},
  {76, 0.75, -3, 0.0017098, 0.67611},
  {67, 1.8, -2, 0.00087675, 1.92346},
  {72, 0.75, -4, 0.0014902, -0.19543},
  {123, 1.8, -3, 0.0010289, -1.04789},
  {118, 1.8, 3, 0.0012626, -2.96258},
  {114, 1.8, -3, 0.0010418, 1.00553},
  {101, 1.8, -4, 0.0010907, -2.95634},
  {94, 0.75, -3, 0.0014223, 0.28042},
  {125, 1.8, 0, 0.0010756, -2.84106},
  {79, 0.75, 2, 0.0012568, 0.30739},
  {85, 0.75, 3, 0.0013144, -1.06851},
  {60, 1.8, -1, 0.00085373, 2.63364},
  {60, 1.8, 2, 0.00083017, 2.19779},
  {116, 1.8, 1, 0.00072395, 2.25124},
  {90, 0.75, -4, 0.0013876, 2.0874},
  {46, 1.8, 1, 0.0010357, 2.35641},
  {125, 4.2, 3, 0.00058129, 1.0997},
  {100, 1.8, 0, 0.00078509, -1.89279},
  {108, 0.75, 2, 0.0011125, 1.19413},
  {76, 1.8, 0, 0.00057678, 0.92792},
  {83, 0.75, -3, 0.00087442, 2.58607},
  {94, 4.2, 1, 0.00045579, -1.38674},
  {56, 0.75, 1, 0.00034584, -1.99747},
  {11, 0.65, 3, 0.025336, 0.80805},
  {28, 1.35, -3, 0.0031883, -1.735},
  {111, 0.75, -2, 0.00076347, -0.2507},
  {69, 1.8, 0, 0.00048929, -0.81246},
  {91, 0.75, -2, 0.00083059, 0.8488},
  {32, 1.35, -1, 0.00082857, -0.6059},
  {51, 0.75, 1, 0.00092822, -2.07355},
  {66, 0.75, 3, 0.0004922, 2.06193},
  {104, 1.8, 1, 0.00041699, 1.45718},
  {53, 0.75, 0, 0.0011772, -2.62064},
  {126, 0.75, -3, 0.00060463, 0.83848},
  {80, 1.8, -1, 0.00038176, -0.90054},
  {97, 1.8, 3, 0.00049026, -3.12759},
  {42, 4.2, -1, 0.00033605, 2.98555},
  {121, 1.8, 0, 0.0004176, 1.11022},
  {57, 0.75, -3, 0.00050512, -0.74598},
  {47, 1.8, -4, 0.00040166, 1.56381},
  {117, 0.75, -3, 0.00043564, -2.35536},
  {64, 1.8, -1, 0.00034336, 0.75526},
  {93, 1.8, 2, 0.00024249, -0.43175},
  {71, 0.75, 1, 0.00033802, 2.41597},
  {104, 1.8, 3, 0.00016924, -1.34734},
  {1, 3.2, -4, 0.2747, -3.09279},
  {2, 1.35, 1, 0.15439, -1.95129},
  {5, 1.35, -4, 0.14476, -0.4559},
  {5, 1.35, 1, 0.074927, 2.9761},
  {4, 3.2, -1, 0.022452, 1.85091},
  {13, 3.2, -3, 0.029491, 2.97796},
  {7, 0.65, -3, 0.044762, 1.70236},
  {10, 1.35, 0, 0.02662, -1.9939},
  {21, 3.2, -3, 0.018512, -1.76447},
  {13, 1.35, 0, 0.015338, 0.08349},
  {9, 0.65, -4, 0.012512, 0.48883},
  {20, 3.2, 0, 0.0074382, 1.48854},
  {23, 3.2, -4, 0.0085096, -0.38153},
  {3, 3.2, -2, 0.0053932, -2.03512},
  {29, 3.2, -3, 0.0067369, -0.4675},
  {12, 3.2, -2, 0.0051497, -0.12312},
  {8, 0.65, 1, 0.0071119, 1.06825},
  {26, 3.2, 0, 0.0055421, 3.03947},
  {14, 3.2, -4, 0.0027541, -2.48323},
  {16, 1.35, 1, 0.0030171, 0.81835},
  {21, 3.2, -2, 0.0022804, -2.77842},
  {30, 1.35, 0, 0.0034754, -1.02991},
  {37, 4.2, -3, 0.002174, 1.7588},
  {23, 3.2, -1, 0.0016302, 1.5222},
  {13, 1.35, 2, 0.0013945, 2.6572},
  {46, 1.8, 0, 0.0023201, 1.93688},
  {35, 4.2, -4, 0.0008838, -3.13838},
  {38, 4.2, 0, 0.0011497, -0.39693},
  {51, 1.8, 0, 0.0016809, -2.12608},
  {45, 1.8, -3, 0.001125, -2.38768},
  {23, 3.2, 1, 0.00070545, 0.77341},
  {53, 1.8, -3, 0.00095574, -1.25589},
  {48, 4.2, -1, 0.00068438, -2.74697},
  {57, 1.8, 0, 0.00070628, -0.58439},
  {39, 4.2, 1, 0.00040258, -0.89898},
  {28, 1.35, 2, 0.0009388, 0.34987},
  {73, 1.8, -3, 0.000617, -2.73801},
  {19, 1.35, 3, 0.00048931, -3.09554},
  {30, 3.2, -2, 0.0005205, -0.78527},
  {83, 1.8, -3, 0.00074316, 0.77111},
  {68, 1.8, -3, 0.00071467, 2.24863},
  {82, 1.8, 1, 0.00067407, -2.85266},
  {78, 1.8, 1, 0.00067604, -1.37573},
  {87, 1.8, 1, 0.00074865, 1.83538},
  {36, 1.8, -1, 0.00065835, 0.32632},
  {61, 0.75, -3, 0.00073702, -0.03839},
  {113, 1.8, 1, 0.00050132, -0.72555},
  {71, 4.2, 1, 0.0004296, 0.31429},
  {108, 1.8, 1, 0.00057552, 0.9341},
  {41, 0.75, -2, 0.00060779, 3.02721},
  {113, 4.2, -3, 0.00031421, -2.2757},
  {92, 1.8, 1, 0.0005124, -0.13849},
  {89, 1.8, -3, 0.00042939, 2.85636},
  {128, 4.2, -4, 0.00034386, 1.12277},
  {63, 1.8, 1, 0.00038993, 3.01635},
  {35, 1.8, 2, 0.00021463, -2.47165},
  {117, 1.8, 1, 0.00041837, -2.307},
  {103, 1.8, 1, 0.00044199, 3.01035},
  {21, 3.2, 2, 0.00027507, -1.88581},
  {59, 0.75, 0, 0.000637, 0.86203},
  {98, 1.8, 1, 0.00032158, -1.62687},
  {53, 4.2, -2, 0.0002165, -2.58976},
  {78, 1.8, -2, 0.00027418, 0.27003},
  {105, 0.75, -3, 0.00038486, -0.50493},
  {95, 1.8, -3, 0.00025246, 0.05455},
  {121, 0.75, 1, 0.00051848, 2.1846},
  {88, 4.2, 2, 0.00021008, -0.4378},
  {32, 0.65, 0, 0.00066786, -2.55037},
  {68, 1.8, 1, 0.00043028, 2.56444},
  {46, 0.75, 3, 0.00041826, 2.00181},
  {54, 1.8, 1, 0.00024594, -0.15745},
  {119, 0.75, -4, 0.00037524, -1.04735},
  {58, 1.8, -4, 0.00020592, 2.93839},
  {33, 4.2, 3, 0.00015063, 0.34339},
  {75, 0.75, -2, 0.00037468, 1.84999},
  {128, 4.2, -2, 0.00019745, 2.24252},
  {107, 4.2, 2, 0.00016198, 0.88931},
  {84, 4.2, -4, 0.0001229, -0.16895},
  {63, 0.75, -2, 0.00022449, -0.04345},
  {123, 0.75, 3, 0.00029779, 1.97752},
  {52, 1.8, 3, 0.00010043, -0.29931},
  {42, 1.8, 2, 0.00011792, -3.07316},
  {39, 0.75, -2, 0.00040247, 1.59762},
  {65, 0.75, -4, 0.00016836, -0.67756},
  {69, 1.8, -1, 0.00010498, -1.32564},
  {110, 0.75, -2, 0.00019015, -2.64218},
  {124, 1.8, -1, 0.00012131, 1.62371},
  {99, 1.8, -4, 0.00010329, -0.26632},
  {76, 4.2, 2, 8.9813e-05, -2.72709},
  {115, 1.8, 3, 9.0007e-05, 0.66132},
  {102, 1.8, -2, 8.6897e-05, 0.54253},
  {48, 0.75, -4, 0.00015224, -1.4514},
  {87, 0.75, -2, 0.00017696, -2.71228},
  {0, 3.0, 3, 0.83139, -2.42123},
  {2, 0.65, -2, 0.057392, 1.15872},
  {7, 0.65, 3, 0.076455, -2.54894},
  {5, 0.65, -2, 0.059296, -1.1433},
  {12, 1.35, 3, 0.026172, 0.08825},
  {3, 0.65, 2, 0.020607, -2.06994},
  {12, 1.35, -3, 0.029132, -2.87514},
  {14, 0.65, 0, 0.026079, -1.2399},
  {10, 0.65, -1, 0.020267, 2.5577},
  {17, 1.35, -3, 0.013371, 1.83575},
  {19, 0.65, 2, 0.01702, -2.9237},
  {12, 1.35, 0, 0.0069451, 2.72864},
  {5, 1.35, 1, 0.0079024, -2.98344},
  {21, 0.65, 1, 0.0095355, 2.91565},
  {15, 0.65, 2, 0.019673, -0.93849},
  {25, 0.65, -2, 0.010115, -0.3484},
  {9, 0.65, 3, 0.026455, 0.1405},
  {20, 0.65, -2, 0.0058227, 0.30754},
  {31, 0.65, 3, 0.005324, -2.83389},
  {37, 1.8, -4, 0.0034323, 0.80004},
  {23, 0.65, 0, 0.00413, -2.89961},
  {17, 0.65, 2, 0.0030262, 1.10453},
  {33, 0.75, -4, 0.0036837, -1.42827},
  {37, 1.8, 0, 0.0023875, -2.72283},
  {27, 1.35, -2, 0.0021023, -2.69366},
  {43, 1.8, -4, 0.0020664, -2.80029},
  {5, 1.35, -4, 0.0036587, 2.96579},
  {25, 3.2, 3, 0.0012391, 2.59955},
  {30, 1.35, 0, 0.0017061, 0.69382},
  {39, 4.2, -2, 0.001162, 1.40787},
  {44, 1.8, -1, 0.0014089, 3.05774},
  {47, 1.8, 3, 0.0014068, -0.22268},
  {8, 0.65, -1, 0.0052744, 0.01705},
  {23, 1.35, -3, 0.0011663, -1.36211},
  {52, 0.75, 3, 0.0016135, 0.9561},
  {34, 4.2, 2, 0.00079388, -2.10442},
  {41, 1.8, 0, 0.0011958, -0.1401},
  {33, 1.8, -1, 0.00085172, 1.12949},
  {49, 0.75, -2, 0.0012618, -1.49541},
  {59, 0.75, -3, 0.0012815, -2.14259},
  {53, 0.75, -1, 0.0010358, -1.61446},
  {29, 1.35, -4, 0.00076826, -3.0791},
  {57, 1.8, 2, 0.00078084, 2.02825},
  {47, 0.75, 0, 0.0011014, 2.44086},
  {65, 1.8, 2, 0.00054308, -0.81163},
  {74, 1.8, 2, 0.00055178, 2.76681},
  {64, 1.8, -2, 0.00053902, 0.43852},
  {40, 4.2, 3, 0.00037057, -1.75206},
  {27, 1.35, 1, 0.00041563, -1.07081},
  {50, 0.75, 1, 0.00070791, -0.74628},
  {70, 0.75, -4, 0.00074298, 1.52123},
  {59, 4.2, 3, 0.0003899, -2.1548},
  {80, 1.8, 2, 0.00039006, 0.96837},
  {68, 0.75, -2, 0.00046101, -1.94021},
  {55, 0.75, -2, 0.00046457, 2.64737},
  {46, 1.8, -3, 0.00044399, -2.63675},
  {78, 1.8, -3, 0.00027608, -0.09709},
  {17, 1.35, -1, 0.0021639, 0.49239},
  {84, 0.75, 3, 0.00044298, 2.60345},
  {41, 1.8, 2, 0.00033079, 1.078},
  {73, 1.8, -4, 0.00025681, -1.69086},
  {90, 0.75, 3, 0.0002999, 2.60879},
  {39, 4.2, -3, 0.00019955, 0.54111},
  {86, 0.75, -4, 0.00029427, 1.96883},
  {63, 0.75, 3, 0.00043208, 1.56537},
  {77, 4.2, -1, 0.00011991, 2.48341},
  {88, 0.75, 0, 0.00025874, -2.05626},
  {57, 0.75, -1, 0.0002426, -1.25568},
  {1, 0.65, -2, 0.8946, 1.59593},
  {2, 0.65, 2, 0.27077, -1.50313},
  {4, 1.35, 0, 0.085689, -0.11124},
  {9, 0.65, 1, 0.052619, -2.48036},
  {4, 0.65, 3, 0.10824, -0.53652},
  {10, 1.35, -3, 0.019123, 1.06051},
  {15, 0.65, -4, 0.011968, -2.4853},
  {6, 1.35, 2, 0.040144, 0.33896},
  {8, 1.35, -1, 0.03001, 2.0197},
  {13, 0.65, 1, 0.0070946, -2.39934},
  {21, 0.65, -1, 0.011236, 1.49749},
  {17, 0.65, 3, 0.0064525, 0.89892},
  {7, 1.35, -4, 0.032239, -1.13163},
  {19, 0.65, -3, 0.0060982, -1.28841},
  {25, 3.2, 0, 0.0036393, 0.84884},
  {26, 3.2, -4, 0.0026365, -2.38796},
  {29, 0.65, -3, 0.00655, 1.60333},
  {18, 3.2, 1, 0.0021093, 1.21854},
  {31, 0.65, 2, 0.0042307, -0.19711},
  {34, 1.8, -3, 0.0019586, -0.37148},
  {26, 1.35, -2, 0.0022258, 1.09181},
  {23, 1.35, 2, 0.0021095, -2.49356},
  {37, 0.75, 2, 0.003339, -0.01008},
  {12, 0.65, -2, 0.0068087, 1.29965},
  {43, 0.75, -4, 0.0033064, 0.1423},
  {5, 1.35, -2, 0.059031, -1.77268},
  {33, 0.75, 1, 0.0022601, 2.68015},
  {11, 0.65, 1, 0.0099979, 1.51899},
  {17, 1.35, -1, 0.000915, -0.619},
  {39, 0.75, 2, 0.0019702, 2.97698},
  {44, 1.8, 0, 0.0011911, -3.01486},
  {55, 0.75, -4, 0.0016856, -0.185},
  {20, 0.65, 2, 0.0018357, 1.59268},
  {49, 0.75, 0, 0.0016604, -0.22641},
  {60, 1.8, -3, 0.00095532, -2.14802},
  {36, 4.2, -2, 0.00056287, 3.03675},
  {47, 0.75, -3, 0.0014018, 2.21266},
  {53, 0.75, 3, 0.0011533, 1.36731},
  {28, 1.35, 2, 0.00072282, 2.56795},
  {41, 0.75, 3, 0.0011002, -0.42135},
  {60, 1.8, 0, 0.00059709, -2.10427},
  {43, 1.8, -2, 0.00073499, -0.45261},
  {35, 0.75, 1, 0.00074991, 1.56058},
  {69, 0.75, -4, 0.0010142, -0.88199},
  {72, 4.2, 0, 0.00036449, -1.7199},
  {14, 0.65, -2, 0.0013787, -2.76291},
  {73, 4.2, -4, 0.00037488, 1.19098},
  {57, 0.75, -3, 0.0008267, -0.19048},
  {22, 0.65, -3, 0.0005502, -0.73226},
  {83, 0.75, -4, 0.00062174, 0.10566},
  {72, 1.8, 2, 0.00039951, -1.29523},
  {52, 1.8, -2, 0.00037496, -2.35922},
  {63, 0.75, 1, 0.0006247, 0.66214},
  {119, 4.2, -4, 0.00022295, -3.07495},
  {71, 4.2, -1, 0.00020003, 0.9722},
  {94, 4.2, -4, 0.00020643, 2.03925},
  {54, 1.8, 0, 0.00029838, 2.20248},
  {67, 0.75, 3, 0.00045604, -1.898},
  {121, 4.2, -2, 0.00022909, 1.84725},
  {45, 1.8, 2, 0.00027862, 2.47528},
  {112, 4.2, 0, 0.00021726, 0.9551},
  {39, 0.75, -2, 0.00075488, -1.50299},
  {60, 1.8, 3, 0.00026991, -1.26131},
  {75, 4.2, -2, 0.00017276, 1.80039},
  {106, 1.8, 0, 0.0003022, -1.11218},
  {101, 1.8, -2, 0.00023986, -1.41154},
  {84, 4.2, -1, 0.00018337, 0.92372},
  {95, 4.2, 2, 0.00015889, -2.68597},
  {31, 3.2, -1, 0.00017939, 2.57536},
  {97, 1.8, 0, 0.00021654, 1.10217},
  {50, 0.75, 3, 0.00029799, -1.94116},
  {118, 0.75, 0, 0.00032895, 1.58515},
  {126, 1.8, 2, 0.00020523, -1.24104},
  {92, 1.8, -2, 0.00020522, 0.63123},
  {77, 0.75, 2, 0.00037547, -0.43978},
  {79, 0.75, 0, 0.00033264, -0.44475},
  {84, 1.8, 1, 0.00018412, -3.13749},
  {115, 0.75, -1, 0.00033145, 0.91537},
  {9, 0.65, 3, 0.492, -0.86379},
  {8, 0.65, -1, 0.157, -0.40961},
  {4, 0.65, 2, 0.11245, -0.55625},
  {5, 1.35, -2, 0.046707, -1.0133},
  {10, 0.65, -1, 0.05875, -1.50825},
  {1, 1.35, -2, 0.017847, 2.01388},
  {24, 0.65, 3, 0.069521, -1.38433},
  {15, 0.65, 0, 0.027101, -1.27494},
  {12, 0.65, -1, 0.023372, -0.62448},
  {2, 0.65, 2, 0.0099264, 2.91869},
  {25, 0.65, -1, 0.025939, -1.58454},
  {11, 0.65, 3, 0.013349, 2.42426},
  {6, 0.65, 2, 0.016185, 3.03046},
  {16, 1.35, 3, 0.023702, -1.979},
  {21, 1.35, -2, 0.010914, 0.06171},
  {23, 0.65, 0, 0.016503, -0.9981},
  {13, 0.65, 3, 0.010463, 0.68046},
  {26, 0.65, 2, 0.0083802, -2.92354},
  {7, 0.65, -3, 0.0038257, 2.29986},
  {18, 1.35, 0, 0.0073612, -2.17112},
  {28, 1.35, -2, 0.0024385, 0.23052},
  {21, 1.35, 3, 0.0028273, -1.6397},
  {36, 0.75, 2, 0.0029247, 1.06691},
  {3, 0.65, -2, 0.0018174, -0.29384},
  {33, 0.75, 3, 0.0028355, 2.46027},
  {34, 1.8, -2, 0.0017753, 1.34774},
  {14, 0.65, -2, 0.0097248, -1.43465},
  {19, 0.65, 3, 0.013916, 0.59204},
  {30, 3.2, -1, 0.00074603, -2.3132},
  {42, 0.75, 2, 0.0011118, -0.80583},
  {30, 3.2, 1, 0.0005174, -1.50286},
  {21, 1.35, 1, 0.0036055, -3.02847},
  {28, 1.35, -4, 0.00061811, -2.31566},
  {38, 0.75, 3, 0.00075886, -0.42357},
  {42, 4.2, -3, 0.00029013, -0.63757},
  {53, 0.75, 2, 0.00063361, 0.3772},
  {42, 1.8, 0, 0.00035972, -2.21719},
  {31, 0.65, -4, 0.00056884, -0.61219},
  {39, 0.75, -2, 0.00037069, -2.07094},
  {35, 0.75, 3, 0.00049804, -1.33182},
  {17, 1.35, -3, 0.016939, -0.67552},
  {54, 0.75, -2, 0.00028366, -2.50435},
  {63, 0.75, 2, 0.00026016, 0.71275},
  {47, 0.75, 0, 0.00022808, -2.48878},
  {51, 1.8, -2, 0.00012064, -0.71256},
  {9, 0.65, 3, 0.23188, -2.52844},
  {16, 0.65, 0, 0.26047, -0.2171},
  {24, 0.65, -4, 0.18488, 0.6873},
  {10, 0.65, -2, 0.10919, -1.12566},
  {4, 0.65, 3, 0.057623, -1.27033},
  {5, 0.65, -2, 0.050005, 0.74035},
  {22, 0.65, 0, 0.11456, -0.48919},
  {0, 1.0, -2, 0.028692, -1.09184},
  {15, 0.65, -2, 0.070452, 1.12349},
  {25, 0.65, -1, 0.086553, 1.13398},
  {12, 1.35, 1, 0.039542, -1.98891},
  {6, 0.65, -4, 0.02727, -2.5011},
  {33, 0.75, -1, 0.063614, -0.71075},
  {13, 1.35, -2, 0.019297, -0.63324},
  {2, 1.35, 3, 0.011132, -0.73535},
  {18, 0.65, 0, 0.054905, 2.43823},
  {21, 0.65, 3, 0.041512, 2.61482},
  {43, 0.75, 3, 0.050275, -0.52536},
  {38, 1.8, -4, 0.027484, -0.91884},
  {7, 0.65, 1, 0.020586, -1.72719},
  {53, 0.75, 0, 0.029403, 3.05788},
  {27, 0.65, -1, 0.032355, -1.63896},
  {34, 1.8, -4, 0.020405, 3.0313},
  {40, 0.75, -1, 0.025253, 0.32988},
  {44, 0.75, -1, 0.030166, 2.48453},
  {4, 1.35, -1, 0.0043082, 2.59901},
  {32, 0.65, 1, 0.016193, -3.12577},
  {18, 1.35, -3, 0.019932, -1.3396},
  {53, 0.75, -4, 0.024999, 0.18761},
  {42, 0.75, -1, 0.018788, -0.28428},
  {47, 0.75, 3, 0.017997, -2.90076},
  {36, 1.8, -2, 0.014029, 1.6836},
  {14, 0.65, 2, 0.027949, 2.68129},
  {26, 3.2, 1, 0.0072923, 1.75203},
  {8, 0.65, -2, 0.058202, 1.09853},
  {56, 0.75, -3, 0.0079579, -2.92834},
  {45, 0.75, 2, 0.0082842, 0.40303},
  {29, 0.65, -4, 0.0068471, -0.77318},
  {48, 0.75, -3, 0.0080707, 0.54351},
  {38, 1.8, 2, 0.0088667, 2.5498},
  {64, 0.75, -4, 0.0073527, -0.60484},
  {12, 1.35, -4, 0.020888, 0.55819},
  {30, 1.35, -1, 0.0028485, 2.47727},
  {60, 0.75, -4, 0.0070713, 1.56545},
  {85, 0.75, -4, 0.0064271, 2.33356},
  {26, 0.65, 3, 0.0012998, 2.09666},
  {60, 1.8, -1, 0.0025813, 2.98693},
  {49, 0.75, 2, 0.0030446, 1.58541},
  {65, 0.75, -1, 0.004273, -0.12615},
  {86, 1.8, 0, 0.0020952, 0.99386},
  {20, 0.65, 0, 0.018636, -0.30137},
  {31, 0.65, 3, 0.0031974, 0.09644},
  {51, 0.75, -2, 0.0029534, 2.44255},
  {41, 0.75, 3, 0.0071478, -3.09825},
  {74, 0.75, -3, 0.0026933, -1.9072},
  {55, 4.2, 2, 0.0010074, 2.56074},
  {37, 1.8, 0, 0.0092448, -0.91286},
  {95, 1.8, -2, 0.0010094, 1.81472},
  {84, 0.75, 3, 0.0027246, 2.64103},
  {71, 0.75, -3, 0.0016186, 1.35723},
  {46, 0.75, -1, 0.0015235, 1.93472},
  {61, 0.75, 3, 0.0026836, 1.89732},
  {66, 0.75, 2, 0.0014689, -1.41903},
  {87, 4.2, -1, 0.00069039, -1.65564},
  {23, 0.65, 2, 0.0052732, 2.05119},
  {76, 1.8, 1, 0.00088443, 1.00442},
  {108, 4.2, -2, 0.00042291, 2.02929},
  {77, 4.2, -2, 0.0006416, 0.84006},
  {63, 0.75, -2, 0.0016123, 2.24108},
  {67, 0.75, -2, 0.0012206, -0.76172},
  {96, 0.75, 3, 0.0011387, 2.0825},
  {54, 4.2, 1, 0.00087067, -2.82103},
  {89, 1.8, -2, 0.00059086, 0.57511},
  {122, 4.2, -2, 0.0002926, 1.981},
  {71, 1.8, 2, 0.00041184, 2.68759},
  {92, 1.8, 0, 0.00042993, -1.58999},
  {80, 0.75, 0, 0.00064209, -2.06141},
  {101, 1.8, -2, 0.00033199, 2.67119},
  {68, 0.75, -4, 0.00066882, 0.54475},
  {62, 0.75, 1, 0.00043612, 0.76099},
  {16, 3.2, 3, 0.031181, 0.58174},
  {75, 4.2, 3, 0.00018319, 2.01655},
  {87, 0.75, 2, 0.00043385, -1.45946},
  {105, 4.2, 3, 0.00015083, 0.04316},
  {50, 0.75, 0, 0.00037491, 0.69673},
  {35, 0.75, 2, 0.015179, 1.61482},
  {106, 1.8, 0, 0.00020807, 2.56692},
  {92, 1.8, -4, 0.000198, -0.31559},
  {70, 1.8, 0, 0.00016211, -2.75812},
  {78, 1.8, -3, 0.000151, 2.78509},
  {118, 0.75, 2, 0.00019769, -0.39935},
  {107, 4.2, 2, 8.4461e-05, 3.05807},
  {82, 0.75, 0, 0.00023013, -0.72111},
  {116, 0.75, -3, 0.00015578, -1.10307},
  {98, 0.75, -1, 0.00016049, 0.05174},
  {55, 4.2, 3, 0.00040701, 2.75806},
  {9, 0.65, -3, 0.32401, 1.53839},
  {7, 0.65, -3, 0.17045, 0.59681},
  {3, 0.65, -1, 0.099978, 2.76954},
  {10, 0.65, -1, 0.19578, 1.63131},
  {20, 0.65, 3, 0.11711, -2.70684},
  {8, 0.65, 2, 0.19362, -3.11236},
  {16, 0.65, 1, 0.1109, 2.30835},
  {3, 3.2, 3, 0.021281, -0.00929},
  {11, 0.65, -3, 0.074156, -3.13826},
  {0, 1.0, 1, 0.019219, -0.06865},
  {12, 1.35, 2, 0.037921, 0.44396},
  {20, 1.35, -1, 0.033425, -2.3124},
  {6, 1.35, 0, 0.20361, -0.49776},
  {15, 0.65, -1, 0.031643, -2.67061},
  {18, 1.35, 1, 0.016571, -1.67604},
  {22, 0.65, 2, 0.023085, -1.70439},
  {14, 0.65, 3, 0.013963, -2.22204},
  {24, 0.65, -1, 0.019081, -0.51782},
  {28, 0.65, 1, 0.016476, 2.54868},
  {5, 0.65, -3, 0.18165, 1.83162},
  {13, 0.65, -1, 0.041189, 1.72332},
  {25, 0.65, 3, 0.004595, -2.02164},
  {26, 1.35, 0, 0.0045203, 2.54638},
  {23, 0.65, -4, 0.0064631, -3.11405},
  {29, 0.65, -3, 0.0031514, 2.43253},
  {18, 1.35, -4, 0.0056654, 0.38557},
  {32, 0.65, -1, 0.0023846, 2.61862},
  {4, 0.65, 1, 0.10881, -0.83845},
  {38, 4.2, 1, 0.00071611, 3.07589},
  {20, 3.2, -2, 0.0045703, 2.23723},
  {53, 4.2, 1, 0.00041281, 3.06586},
  {32, 1.35, -4, 0.0006711, 2.54067},
  {69, 4.2, 1, 0.00032588, 3.0728},
  {36, 0.75, -1, 0.00062624, 2.23584},
  {85, 4.2, 1, 0.00026437, 3.07306},
  {102, 4.2, 1, 0.00024301, 3.07307},
  {27, 0.65, -3, 0.0045637, 1.51727},
  {118, 4.2, 1, 0.00021132, 3.07318},
  {46, 1.8, 1, 0.00021036, -3.08078},
  {61, 1.8, 1, 0.00024057, 3.07555},
  {30, 0.65, -1, 0.0003676, 1.79869},
  {40, 4.2, 0, 0.00015373, 0.05566},
  {77, 1.8, 1, 0.00018818, 3.07255},
  {38, 1.8, 2, 0.0001584, 0.32539},
  {32, 1.35, 2, 0.00023141, -2.6033},
  {93, 1.8, 1, 0.00017323, 3.07317},
  {127, 1.8, 1, 0.00015163, 3.07048},
  {6, 0.65, 3, 0.2298, -0.94267},
  {14, 0.65, 1, 0.20891, 2.35481},
  {9, 0.65, -2, 0.14429, 1.09935},
  {12, 0.65, 3, 0.15489, -2.50263},
  {2, 1.35, -4, 0.042541, -0.19923},
  {5, 0.65, -2, 0.044884, 2.97288},
  {18, 0.65, -1, 0.069144, 1.09668},
  {15, 0.65, -3, 0.062054, 1.95031},
  {10, 0.65, 2, 0.041202, -2.3124},
  {4, 0.65, 3, 0.029041, 2.27506},
  {29, 1.35, 2, 0.042774, 2.90856},
  {28, 1.35, -1, 0.030365, -1.94147},
  {44, 0.75, 2, 0.049916, -0.39001},
  {23, 0.65, -4, 0.036651, 0.88343},
  {7, 0.65, -2, 0.015303, -1.58527},
  {44, 1.8, -2, 0.021952, -1.78088},
  {22, 0.65, -1, 0.022282, 2.31208},
  {63, 0.75, -3, 0.027092, -1.10971},
  {49, 0.75, -4, 0.027228, -2.07422},
  {25, 1.35, 0, 0.019249, 0.90062},
  {35, 0.75, 2, 0.032833, -3.10124},
  {1, 3.2, -1, 0.0045034, -0.87439},
  {78, 0.75, -4, 0.035607, -1.15093},
  {11, 0.65, -1, 0.022151, -2.81915},
  {17, 1.35, 3, 0.0094455, -0.30571},
  {27, 1.35, -4, 0.015258, 0.49087},
  {54, 4.2, -1, 0.0114, 1.58648},
  {54, 4.2, 2, 0.01067, -2.00951},
  {76, 4.2, 0, 0.011172, 0.97095},
  {89, 1.8, -3, 0.016782, -2.22002},
  {57, 1.8, -3, 0.012602, 2.52987},
  {21, 0.65, 3, 0.017085, -1.74015},
  {13, 0.65, -2, 0.010826, 2.99609},
  {50, 0.75, 0, 0.019179, -1.60979},
  {70, 0.75, 2, 0.022792, 1.98896},
  {75, 4.2, -1, 0.0082004, 0.25112},
  {83, 1.8, 1, 0.01413, 2.7665},
  {106, 0.75, -1, 0.017854, 2.97966},
  {98, 0.75, 3, 0.021194, 1.45999},
  {37, 1.8, -1, 0.010916, 0.91094},
  {42, 0.75, 0, 0.015238, 2.92568},
  {94, 1.8, 3, 0.011797, 3.048},
  {32, 1.35, 2, 0.013273, -0.20939},
  {47, 0.75, -4, 0.015113, -0.78041},
  {85, 1.8, -4, 0.0097712, -1.14163},
  {107, 0.75, 3, 0.014239, 0.21757},
  {53, 1.8, -4, 0.0099844, 2.58462},
  {84, 4.2, -1, 0.0067577, -1.47487},
  {65, 0.75, -4, 0.013795, -1.77787},
  {99, 0.75, -2, 0.011947, -1.98592},
  {33, 1.8, -4, 0.0075746, 2.54811},
  {89, 0.75, 1, 0.011816, 0.07102},
  {42, 1.8, -3, 0.010204, 2.02727},
  {122, 1.8, -3, 0.0084526, 1.11281},
  {113, 1.8, 3, 0.0050388, -1.44572},
  {38, 0.75, -4, 0.0077717, -1.60653},
  {60, 0.75, -2, 0.010625, 0.37393},
  {16, 0.65, 0, 0.006677, -0.5542},
  {125, 0.75, 0, 0.01004, 0.38528},
  {76, 4.2, -4, 0.0047651, -3.09505},
  {102, 1.8, 0, 0.0060203, 0.32855},
  {116, 0.75, 1, 0.0084306, -2.37221},
  {33, 1.8, -2, 0.0039228, -2.60361},
  {92, 1.8, -2, 0.0061948, -0.4603},
  {97, 0.75, 0, 0.0096, 1.9602},
  {20, 1.35, 1, 0.0098922, 3.00445},
  {70, 1.8, -2, 0.005283, -0.48732},
  {57, 0.75, 1, 0.0090634, 2.6089},
  {73, 0.75, 2, 0.0077275, 0.66753},
  {81, 4.2, 2, 0.003486, -2.92847},
  {105, 0.75, -4, 0.006288, 0.03365},
  {1, 3.2, 1, 0.00095761, -1.32034},
  {118, 0.75, 3, 0.0064901, -2.99156},
  {47, 1.8, 1, 0.005521, -1.39531},
  {112, 0.75, -1, 0.0068953, 1.36458},
  {38, 1.8, 1, 0.004127, 1.59318},
  {63, 1.8, -1, 0.00535, 0.47505},
  {127, 1.8, -3, 0.0043237, -1.74102},
  {117, 1.8, -2, 0.0036439, -0.29382},
  {122, 1.8, 3, 0.0034321, -0.02842},
  {25, 0.65, -4, 0.0015431, -0.95748},
  {91, 0.75, 1, 0.0051584, 2.17462},
  {81, 1.8, -3, 0.0037998, -2.39941},
  {40, 0.75, -4, 0.0044891, -0.47504},
  {101, 1.8, 3, 0.002871, 1.81015},
  {84, 4.2, 0, 0.0026644, 0.61857},
  {110, 1.8, 2, 0.0032918, -1.14915},
  {64, 4.2, 2, 0.0025122, -1.99579},
  {51, 0.75, -3, 0.0048003, 3.0968},
  {111, 4.2, -4, 0.0020176, -1.20612},
  {74, 1.8, -2, 0.0031239, -2.83782},
  {19, 0.65, -3, 0.017109, 3.01558},
  {67, 0.75, -4, 0.0033825, -2.69786},
  {33, 1.8, 0, 0.0016374, 2.55522},
  {128, 1.8, 2, 0.0022119, 0.22406},
  {120, 0.75, 0, 0.0026917, 1.12098},
  {102, 1.8, -2, 0.0017781, -1.52377},
  {59, 0.75, 0, 0.0035042, 1.06845},
  {83, 4.2, -2, 0.0012209, -0.24137},
  {67, 1.8, 0, 0.0014815, -1.24719},
  {8, 0.65, 2, 0.0028361, -0.13397},
  {96, 0.75, -2, 0.0024327, -0.04231},
  {26, 0.65, 1, 0.0052037, 2.50537},
  {114, 0.75, 0, 0.0019505, 0.99392},
  {45, 1.8, 0, 0.0022518, 0.7938},
  {13, 0.65, -3, 0.23479, 0.03684},
  {3, 0.65, -3, 0.13371, -2.50441},
  {19, 0.65, -3, 0.32094, 1.13066},
  {8, 0.65, -1, 0.17265, 1.98151},
  {13, 1.35, -1, 0.11294, -2.14877},
  {16, 1.35, 2, 0.14264, 0.32897},
  {10, 3.2, 2, 0.079017, -1.3814},
  {17, 1.35, -4, 0.10718, 2.81266},
  {6, 1.35, -1, 0.038188, 0.24567},
  {24, 0.65, -2, 0.11864, -0.61659},
  {8, 3.2, 3, 0.051585, 1.59391},
  {11, 1.35, 0, 0.056653, 0.5289},
  {21, 1.35, 3, 0.082063, -1.4874},
  {47, 0.75, -4, 0.11232, 2.59154},
  {21, 1.35, -1, 0.072059, -2.46043},
  {45, 0.75, 3, 0.069428, 1.12851},
  {29, 0.65, -3, 0.061143, -2.80225},
  {48, 1.8, -1, 0.035959, -0.47458},
  {6, 1.35, -3, 0.017598, 1.10846},
  {77, 1.8, 3, 0.04066, 2.62034},
  {26, 0.65, 2, 0.039198, 1.44961},
  {2, 0.65, 1, 0.0037603, -1.52607},
  {35, 0.75, -3, 0.03316, 1.51062},
  {77, 1.8, -1, 0.030705, -2.19532},
  {107, 1.8, 3, 0.025634, -2.55345},
  {13, 1.35, 2, 0.0096314, 2.00299},
  {40, 0.75, -3, 0.026843, -0.35589},
  {27, 1.35, -2, 0.016591, -2.8114},
  {108, 1.8, -1, 0.022888, 3.13574},
  {23, 0.65, -4, 0.052143, -3.0566},
  {44, 0.75, -1, 0.029251, -1.08811},
  {38, 0.75, 1, 0.013448, 2.50764},
  {77, 1.8, -3, 0.016043, 1.60223},
  {51, 0.75, 1, 0.0094293, -2.49},
  {107, 1.8, -3, 0.014082, -1.47035},
  {32, 3.2, 0, 0.0054689, 1.94124},
  {42, 0.75, -1, 0.015467, 2.10957},
  {50, 4.2, -2, 0.010443, -0.35918},
  {4, 0.65, 2, 0.032495, 2.31188},
  {17, 1.35, -2, 0.064412, -1.88288},
  {80, 0.75, -2, 0.01671, -0.31296},
  {28, 0.65, 2, 0.012649, -2.75596},
  {73, 0.75, -1, 0.012057, 1.30331},
  {49, 0.75, -4, 0.013005, -0.27678},
  {57, 4.2, 0, 0.0041652, -0.28632},
  {82, 0.75, 3, 0.014661, -0.34924},
  {52, 0.75, -4, 0.012571, 2.58589},
  {54, 0.75, 3, 0.0097386, -2.37795},
  {70, 0.75, 2, 0.0075008, -1.91426},
  {38, 1.8, -1, 0.0071953, -1.9391},
  {104, 0.75, -2, 0.0094857, 0.70562},
  {36, 1.8, 3, 0.00599, -0.66889},
  {111, 0.75, -1, 0.0095898, -0.75232},
  {64, 4.2, -2, 0.0036127, 0.68277},
  {1, 0.65, -3, 0.0053775, 2.6005},
  {31, 1.35, -3, 0.0045044, -3.00751},
  {67, 0.75, 2, 0.006698, -2.99307},
  {17, 3.2, 0, 0.035488, -2.62686},
  {60, 1.8, 2, 0.0050445, 2.5413},
  {43, 0.75, 3, 0.0050478, -3.06397},
  {114, 0.75, 2, 0.0062006, 2.2011},
  {89, 4.2, 0, 0.0024611, -0.07783},
  {31, 1.35, 2, 0.0026834, -1.34252},
  {79, 4.2, 2, 0.0041093, -2.48687},
  {102, 0.75, 2, 0.0061198, -1.49153},
  {10, 1.35, -3, 0.025416, 1.41192},
  {93, 0.75, 3, 0.0055899, -0.63925},
  {123, 1.8, 3, 0.0030735, -0.02067},
  {99, 0.75, 1, 0.0052463, -0.25053},
  {56, 0.75, -3, 0.0069861, 0.79499},
  {61, 4.2, -3, 0.0023119, -2.25722},
  {88, 1.8, -2, 0.0027799, 0.36413},
  {21, 3.2, 1, 0.019256, -2.71869},
  {110, 0.75, -3, 0.0068191, 2.03237},
  {108, 1.8, 1, 0.0036218, -1.09937},
  {65, 1.8, 0, 0.0025923, -2.67948},
  {89, 4.2, 2, 0.0016914, 1.6487},
  {122, 4.2, 0, 0.0012454, -0.10775},
  {128, 1.8, -4, 0.0016907, -2.51339},
  {71, 1.8, -3, 0.0017819, 0.34496},
  {41, 0.75, 2, 0.0027432, -1.56608},
  {25, 0.65, 1, 0.016028, 0.61056},
  {97, 0.75, 0, 0.0030585, -1.7631},
  {59, 0.75, 0, 0.0062991, -1.56789},
  {95, 1.8, -2, 0.0017041, 1.73935},
  {69, 1.8, 0, 0.0023926, 1.32201},
  {34, 0.75, 1, 0.002399, -1.20097},
  {86, 1.8, -4, 0.0013973, 0.39849},
  {101, 0.75, -4, 0.002532, -2.16593},
  {63, 1.8, 3, 0.0013104, -1.39758},
  {115, 0.75, -1, 0.0018669, -0.28723},
  {124, 1.8, -3, 0.001426, -0.62525},
  {118, 0.75, 1, 0.0016154, 0.99935},
  {112, 0.75, 3, 0.0017151, 1.80652},
  {128, 4.2, 2, 0.00095941, -2.98813},
  {104, 1.8, 1, 0.0014399, 1.80347},
  {73, 1.8, 3, 0.0014806, -0.03369},
  {79, 4.2, 1, 0.00069974, 0.01703},
  {83, 0.75, -2, 0.0013679, -2.92206},
  {126, 4.2, -1, 0.00056252, -2.59077},
  {119, 1.8, -3, 0.0007428, 1.99185},
  {100, 1.8, -2, 0.0010545, 0.35547},
  {58, 1.8, -4, 0.00099706, -1.48531},
  {48, 1.8, 1, 0.00074537, -0.76378},
  {59, 4.2, -1, 0.00081975, -2.7129}
  };
  static constexpr int start[]={0,0,0,50,70,95,133,179,266,289,299,334,427,492,567,585,668,761,820,838,930,1025,1130,1150,1189,1264,1319,1334,1405,1461,1534,1618,1683,1742,1813,1859,1941,2046,2147,2232,2337,2442,2535,2603,2681,2726,2822,2869,2974,3079};
  static constexpr int edges[]={0,1,2,4,8,12,16,22,28,32,44,54,64,88,108,128};
  static constexpr double energy[49][15]={
 {},
 {},
 {0.89985, 0.0, 0.42782, 0.1729, 0.057202, 0.028493, 0.019168, 0.010899, 0.0060821, 0.0068, 0.0036434, 0.002499, 0.002403, 0.0012857, 0.00088071},
 {0.62882, 0.15702, 0.079666, 0.033658, 0.010927, 0.0049701, 0.0027969, 0.001111, 0.0003873, 0.0002129, 5.9096e-05, 4.2248e-05, 4.7825e-05, 3.2274e-05, 2.6326e-05},
 {0.69158, 0.18743, 0.096616, 0.040926, 0.013245, 0.0061636, 0.0039025, 0.0021903, 0.0012079, 0.0013118, 0.00065344, 0.00040857, 0.00032474, 0.00012686, 7.7157e-05},
 {0.85427, 0.27662, 0.14875, 0.064053, 0.021917, 0.011245, 0.0076688, 0.0043913, 0.0024512, 0.0027242, 0.0014308, 0.00095471, 0.00086557, 0.00040599, 0.00023579},
 {0.44896, 0.20255, 0.11599, 0.05319, 0.018625, 0.0092765, 0.0060464, 0.0031891, 0.0016207, 0.0015412, 0.00055944, 0.00023605, 0.00010778, 3.7667e-05, 2.724e-05},
 {0.61567, 0.29817, 0.2759, 0.096284, 0.019546, 0.0022921, 0.0008401, 0.00014402, 0.00011316, 0.00012291, 8.2688e-05, 6.5728e-05, 7.877e-05, 5.3276e-05, 4.3674e-05},
 {0.45219, 0.40555, 0.20757, 0.023365, 0.0038622, 0.00098019, 0.00063751, 0.00021182, 0.00018656, 0.0001163, 4.4427e-05, 3.3875e-05, 4.1502e-05, 3.3989e-05, 3.0089e-05},
 {0.3209, 0.4965, 0.25763, 0.023031, 0.0013662, 0.00074263, 0.00049882, 0.00025235, 0.00013478, 0.00014221, 7.8211e-05, 5.3236e-05, 5.78e-05, 3.3471e-05, 3.2087e-05},
 {0.25624, 0.36684, 0.39845, 0.063177, 0.024844, 0.0043312, 0.0032077, 0.0010937, 0.00042126, 0.00034947, 0.00035553, 0.00029179, 0.00057067, 0.00041347, 0.0001942},
 {0.040632, 0.11793, 0.27418, 0.16997, 0.2777, 0.04972, 0.1055, 0.080119, 0.060656, 0.037675, 0.026301, 0.0087, 0.0083319, 0.0017282, 0.00078121},
 {0.12046, 0.20694, 0.41331, 0.22513, 0.12791, 0.11351, 0.04715, 0.035826, 0.027285, 0.020763, 0.0063185, 0.004086, 0.0012534, 0.00020908, 9.2041e-05},
 {0.13105, 0.5135, 0.32346, 0.22045, 0.22743, 0.063816, 0.019378, 0.014384, 0.0031125, 0.0031313, 0.00015463, 9.7717e-05, 0.00014763, 8.2531e-05, 5.0079e-05},
 {0.661, 0.28927, 0.10628, 0.038948, 0.0074912, 0.011059, 0.0016877, 0.00063062, 0.00028189, 0.0002834, 0.00012138, 7.0699e-05, 4.9678e-05, 1.5206e-05, 1.38e-05},
 {0.6123, 0.22885, 0.048041, 0.14684, 0.049434, 0.031244, 0.04234, 0.013817, 0.012986, 0.0095174, 0.0038793, 0.0024904, 0.0018894, 0.0010702, 0.0011779},
 {0.12544, 0.14946, 0.34024, 0.24881, 0.053642, 0.065839, 0.093309, 0.039085, 0.0036374, 0.0064402, 0.0024579, 0.0013962, 0.0016645, 0.0011181, 0.00076048},
 {0.043213, 0.37583, 0.47233, 0.18691, 0.17247, 0.079092, 0.033165, 0.015444, 0.004346, 0.0073006, 0.0020485, 0.0010625, 0.0010734, 0.00045582, 0.0003123},
 {0.10867, 0.18474, 0.5121, 0.093715, 0.0093542, 0.0010016, 0.0004419, 2.7934e-05, 1.4923e-05, 1.1019e-05, 7.8094e-07, 5.6199e-07, 3.8003e-06, 0.00064657, 0.00064064},
 {0.05121, 0.19153, 0.11252, 0.10003, 0.33801, 0.078439, 0.20137, 0.024394, 0.01129, 0.069494, 0.0024948, 0.0028295, 0.0028825, 0.00083146, 0.00056763},
 {0.22049, 0.419, 0.14883, 0.17967, 0.19531, 0.073022, 0.07044, 0.038211, 0.076401, 0.079817, 0.02492, 0.015657, 0.0086692, 0.0019959, 0.0006483},
 {0.0045264, 0.14574, 0.25266, 0.25396, 0.27413, 0.15684, 0.073218, 0.11747, 0.045069, 0.072756, 0.038679, 0.033307, 0.048805, 0.012186, 0.0071119},
 {0.29339, 0.63529, 0.12703, 0.062843, 0.0090104, 0.014523, 0.0093021, 0.00063505, 8.7889e-05, 9.6341e-05, 6.9748e-05, 6.1232e-05, 7.6401e-05, 5.436e-05, 4.5055e-05},
 {0.89846, 0.037026, 0.078783, 0.094415, 0.0354, 0.021256, 0.019801, 0.010869, 0.0033688, 0.0017711, 0.00049332, 0.00035894, 0.00057387, 0.00037745, 0.0003156},
 {0.34919, 0.23067, 0.13882, 0.19114, 0.13181, 0.088736, 0.05676, 0.025154, 0.021338, 0.0042478, 0.00024564, 0.00019665, 0.0049615, 0.0032635, 0.0022105},
 {0.26294, 0.22802, 0.42461, 0.27324, 0.11786, 0.10873, 0.008307, 0.0021633, 0.0016597, 0.00082965, 0.00075048, 0.00051299, 0.00024818, 0.00011511, 9.237e-05},
 {0.75872, 0.039742, 0.17262, 0.23898, 0.0052767, 0.0014157, 0.00078472, 0.0004545, 0.00023088, 0.00025048, 0.00013469, 9.3185e-05, 9.0534e-05, 4.9263e-05, 3.3934e-05},
 {0.18724, 0.3237, 0.21625, 0.34188, 0.062329, 0.036203, 0.061925, 0.15106, 0.066257, 0.020132, 0.034967, 0.0062017, 0.00055314, 4.4356e-05, 2.4836e-05},
 {0.099489, 0.16195, 0.18288, 0.2757, 0.15043, 0.10053, 0.045095, 0.027371, 0.0073875, 0.0087525, 0.0032116, 0.0014726, 0.00077269, 0.00028616, 0.00014057},
 {0.20956, 0.17689, 0.2611, 0.25466, 0.07887, 0.03267, 0.023287, 0.012612, 0.0058608, 0.004883, 0.0012586, 0.00038079, 0.00015357, 3.0306e-05, 2.2933e-05},
 {0.44103, 0.15657, 0.22826, 0.24765, 0.028523, 0.061598, 0.018462, 0.028287, 0.0021393, 0.013221, 0.0046313, 0.0027834, 0.0033559, 0.00078572, 0.00016933},
 {0.42755, 0.25812, 0.34557, 0.17777, 0.010261, 0.022692, 0.024354, 0.0090923, 0.0068862, 0.02141, 0.009601, 0.0030977, 0.00099495, 0.0002831, 0.0001613},
 {0.67231, 0.28422, 0.091379, 0.012312, 0.0066244, 0.0045266, 0.004888, 0.0044661, 0.0073642, 0.01216, 0.0014889, 0.0015694, 0.0017242, 0.00054635, 0.00011388},
 {0.72013, 0.14659, 0.010614, 0.012387, 0.070025, 0.039013, 0.052899, 0.030091, 0.018798, 0.021028, 0.0061095, 0.0061215, 0.0035701, 0.00053194, 0.00020309},
 {0.6692, 0.12793, 0.22972, 0.086712, 0.019643, 0.035183, 0.014074, 0.0056787, 0.0067821, 0.0033157, 0.00065278, 0.00025596, 8.133e-05, 0.00016787, 0.00049475},
 {0.11932, 0.14543, 0.48703, 0.25524, 0.045785, 0.055598, 0.022167, 0.0053499, 0.0076374, 0.0043265, 0.0019633, 0.0008323, 0.00082022, 0.00044072, 0.0005875},
 {0.062039, 0.10466, 0.059796, 0.058225, 0.056533, 0.039102, 0.2194, 0.16215, 0.13054, 0.34429, 0.044116, 0.018175, 0.014387, 0.053928, 0.045044},
 {0.1088, 0.34955, 0.099895, 0.086212, 0.058682, 0.20146, 0.14347, 0.052456, 0.083979, 0.044111, 0.018548, 0.011131, 0.01144, 0.0040568, 0.0033367},
 {0.25483, 0.33003, 0.09336, 0.17691, 0.13139, 0.04428, 0.071336, 0.13056, 0.029841, 0.13532, 0.15362, 0.086657, 0.049241, 0.00063184, 0.00023042},
 {0.6057, 0.22437, 0.2413, 0.41283, 0.13716, 0.21139, 0.15868, 0.06883, 0.036473, 0.066518, 0.024627, 0.026937, 0.023574, 0.012839, 0.0041765},
 {0.68543, 0.0080293, 0.14827, 0.28291, 0.18112, 0.041512, 0.076591, 0.034634, 0.021481, 0.026534, 0.014072, 0.0096575, 0.0084308, 0.0080048, 0.0054817},
 {0.33099, 0.11378, 0.33432, 0.12887, 0.061321, 0.050223, 0.041914, 0.034245, 0.010823, 0.0069732, 0.0044253, 0.0020751, 0.0032906, 0.0017658, 0.0018854},
 {0.8481, 0.093802, 0.041614, 0.10009, 0.046858, 0.047701, 0.027587, 0.01165, 0.0078353, 0.0097204, 0.0047143, 0.0021133, 0.0020504, 0.00056994, 0.00021733},
 {0.98391, 0.017322, 0.029156, 0.0093941, 0.032508, 0.015857, 0.013915, 0.011057, 0.0075516, 0.0075574, 0.0031725, 0.0030792, 0.0022575, 0.0011825, 0.0012526},
 {0.015582, 0.015911, 0.14564, 0.31081, 0.47862, 0.041123, 0.014114, 0.08372, 0.002648, 0.0059476, 0.00094961, 0.00042857, 0.00024282, 0.00010193, 4.1607e-05},
 {0.026348, 0.014895, 0.06898, 0.086087, 0.28635, 0.29596, 0.12762, 0.22396, 0.01592, 0.12983, 0.059526, 0.015827, 0.0089677, 0.002584, 0.00043053},
 {0.025904, 0.022571, 0.14895, 0.31773, 0.38958, 0.12203, 0.15831, 0.023669, 0.0031878, 0.001224, 5.1779e-05, 1.5195e-05, 7.8138e-06, 3.9259e-06, 3.0865e-06},
 {0.031303, 0.040933, 0.050725, 0.25337, 0.22359, 0.23246, 0.081778, 0.074274, 0.051265, 0.078788, 0.064646, 0.054511, 0.072335, 0.054756, 0.028922},
 {0.0047473, 0.047295, 0.14657, 0.20205, 0.17064, 0.44549, 0.46327, 0.1283, 0.06472, 0.065215, 0.18297, 0.021378, 0.094857, 0.06274, 0.024584}
  };
  data[0][0][1]=1;
  for(int k=1;k<=128;k+=2)data[1][k-1][1]=float((k%4==1?8.:-8.)/(pi*pi*k*k));
  for(int w=2;w<49;++w){
   std::complex<double> spectrum[128]{};
   for(int m=start[w];m<start[w+1];m++){
    const auto& r=modes[m];
    for(int k=1;k<=128;k++){
     double d=(k-r.center)/r.width;
     if(r.center && std::abs(d)>7)continue;
     double mag=r.amplitude*(r.center?std::exp(-.5*d*d):std::pow(k,-r.width));
     spectrum[k-1]+=std::polar(mag,r.phase+pi*.25*k*r.slope);
    }
   }
   for(int b=0;b<15;b++){
    int lo=edges[b],hi=edges[b+1];double power=0;
    for(int j=lo;j<hi;++j)power+=std::norm(spectrum[j]);
    // Fill an unvoiced upper band with diffuse, deterministic partials.
    if(power<.04*energy[w][b]*energy[w][b]&&b>=9){
     power=0;
     for(int j=lo;j<hi;++j){
      spectrum[j]=std::polar(1./(1+j),.71*j*j+.3*w*j);
      power+=std::norm(spectrum[j]);
     }
    }
    const double gain=energy[w][b]/std::sqrt(std::max(1e-32,power));
    for(int j=lo;j<hi;++j){
     data[w][j][0]=float(gain*spectrum[j].imag());
     data[w][j][1]=float(gain*spectrum[j].real());
    }
   }
  }
 }
};
inline const SintezPalette waveHarmonics{};
}



#include <array>
#include <complex>
#include <cmath>
namespace spirebridge {
// Off-RT mathematical synthesis of eight bandlimited cycles for one wave.
// An owner must prepare/share this object before any realtime lookup.
class HarmonicWave {
 struct Point {float value,slope;};
 std::array<std::array<Point,4096>,8> bands_{};
 int wave_=-1;float leading_=0,trailing_=0;
 static void inverse(std::array<std::complex<double>,4096>&a){
  for(int i=1,j=0;i<4096;i++){int bit=2048;for(;j&bit;bit>>=1)j^=bit;j^=bit;if(i<j)std::swap(a[i],a[j]);}
  for(int len=2;len<=4096;len<<=1){double angle=2*std::acos(-1.)/len;std::complex<double> step(std::cos(angle),std::sin(angle));
   for(int b=0;b<4096;b+=len){std::complex<double>w=1;for(int j=0;j<len/2;j++){auto u=a[b+j],v=a[b+j+len/2]*w;a[b+j]=u+v;a[b+j+len/2]=u-v;w*=step;}}}
 }
 public:
 bool prepare(int wave,bool nativeGrid=true){
  if(wave<0||wave>=49)return false;
  for(int band=0;band<8;band++){
   std::array<std::complex<double>,4096>a{};
{for(int k=1;k<=(128>>band);k++){a[k]={waveHarmonics[wave][k-1][0]*.5,-waveHarmonics[wave][k-1][1]*.5};a[4096-k]=std::conj(a[k]);}}
   inverse(a);
   for(int i=0;i<4096;i++){double value=a[i].real(),next=a[(i+1)&4095].real();if(wave==0&&(i==0||i==2048))value=0;if(wave==0&&(i==4095||i==2047))next=0;if(nativeGrid){double v=std::round(value*1000000.),n=std::round(next*1000000.);bands_[band][i]={float(v/1000000.),float((n-v)/1000000.)};}else bands_[band][i]={float(value),float(next-value)};}
  }
  double angle=4095.*(2*std::acos(-1.)/4096);
  if(wave==0)leading_=float(-.5*std::sin(angle)); // preceding Classic127 is minus-halfSin
  else leading_=float(double(waveHarmonics[wave-1][0][0])*std::cos(angle)+double(waveHarmonics[wave-1][0][1])*std::sin(angle));
  double next=0;if(wave<48)for(int k=0;k<128;k++)next+=waveHarmonics[wave+1][k][0];trailing_=float(next); // final native sentinel is a negligible subnormal
  wave_=wave;return true;
 }
 int wave()const{return wave_;}
 // Native integer lookup can reach a neighbouring band at the exact endpoints.
 // Cross-wave endpoints are generated from neighbouring harmonic recipes.
 bool sampleNativeRaw(float phase,int band,float&out,int indexShift=0)const{
  if(!std::isfinite(phase)||band<0||band>7||phase< -1||phase>4096)return false;
  if(indexShift!=0){out=sampleRaw(phase,band,indexShift);return true;}
  int index=int(phase);
  if(index==-1){out=band==0?leading_:sampleRaw(4095,band-1);return true;}
  if(index==4096){out=band==7?trailing_:sampleRaw(0,band+1);return true;}
  out=sampleRaw(phase,band);return true;
 }
 // Same as sampleNativeRaw for a caller that guarantees a finite phase in [-1,4096] and band 0..7.
 float sampleNativeRawUnchecked(float phase,int band,int indexShift)const{
  if(indexShift!=0)return sampleRaw(phase,band,indexShift);
  int index=int(phase);
  if(index==-1)return band==0?leading_:sampleRaw(4095,band-1);
  if(index==4096)return band==7?trailing_:sampleRaw(0,band+1);
  return sampleRaw(phase,band);
 }
 // Preserve a signed interpolation fraction across native adjacent-band addressing.
 const float* bandPairs(int band)const{return &bands_[band][0].value;} /* {value,slope} pairs, 4096 per band */
 float samplePoint(int index,float fraction,int band)const{const auto&p=bands_[band][index&4095];float delta=p.slope*fraction;return p.value+delta;}
 float sampleRaw(float phase,int band,int shift=0)const{
  int raw=int(phase),index=((raw&4095)+(shift&4095))&4095;const auto&p=bands_[band][index];float delta=p.slope*(phase-float(raw));return p.value+delta;
 }
};
}



// ---- inline_policy.h ----

// Help the compiler specialize hot reader calls without changing DSP arithmetic.
#if defined(_MSC_VER)
#define SPIREBRIDGE_FORCE_INLINE __forceinline
#elif defined(__GNUC__) || defined(__clang__)
#define SPIREBRIDGE_FORCE_INLINE inline __attribute__((always_inline))
#else
#define SPIREBRIDGE_FORCE_INLINE inline
#endif



// ---- primary_wave.h ----


#include <array>
#include <complex>
#include <cmath>
namespace spirebridge {
// Shared off-RT Fourier synthesis of128 Classic primary forms.4MiB prepared.
class PrimaryWaveBank {
 struct Point {float value,slope;};std::array<std::array<Point,4096>,128> bands_{};bool ready_=false;
 static void inverse(std::array<std::complex<double>,4096>&a){
  for(int i=1,j=0;i<4096;i++){int bit=2048;for(;j&bit;bit>>=1)j^=bit;j^=bit;if(i<j)std::swap(a[i],a[j]);}
  for(int len=2;len<=4096;len<<=1){double angle=2*std::acos(-1.)/len;std::complex<double>step(std::cos(angle),std::sin(angle));for(int b=0;b<4096;b+=len){std::complex<double>w=1;for(int j=0;j<len/2;j++){auto u=a[b+j],v=a[b+j+len/2]*w;a[b+j]=u+v;a[b+j+len/2]=u-v;w*=step;}}}
 }
 public:
 bool prepare(bool nativeGrid=true){if(ready_)return true;for(int band=0;band<128;band++){
  std::array<std::complex<double>,4096>a{};
  const auto* p=classic_response[band];
  const double pi=std::acos(-1.), pitch=440*std::exp2((band-69.)/12)/22050.;
  auto envelope=[&](double x){
   double q=x*x, z=p[3]*std::log(x/p[2]);
   return p[0]*q/(1+p[1]*q*q)-.5*(z>40 ? z : std::log1p(std::exp(z)));
  };
  const double gain=classicFundamentalScaleAtBand(band)/pi, ref=envelope(pitch);
  for(int k=1;k<2048;k++){
   double x=k*pitch, mag=gain*std::exp(envelope(x)-ref)/k;
   if(mag<1e-10)continue;
   double q=x*x,phase=x*(p[4]+q*(p[5]+q*(p[6]+q*p[7])));
   a[k]={-mag*std::sin(phase),mag*std::cos(phase)};
   a[4096-k]=std::conj(a[k]);
  }

  // Shared low-rank correction of the upper register's spectral rolloff.
  static constexpr double response[][48]={
  {0.031592, -0.015691, 0.029894, 0.051427, 0.03877, -0.011541, 0.012113, 0.025425, 0.0080573, -0.04179, -0.074037, -0.062697, -0.023283, 0.022295, -0.0043997, 0.011393, 0.0022799, 0.0019375, -0.0051328, 0.00052651, 0.00012085, 0.0004877, -0.00082292, 0.0032072, -0.62964, 0.51018, -0.46792, -0.17057, 0.0018579, 0.083393, 0.13587, 0.093184, -0.042985, -0.14445, -0.10468, 0.0073204, 0.052284, 0.066162, -0.0016751, -0.018467, 0.0069039, 0.0073274, 0.0079003, 0.005423, 0.0074848, 0.003334, 0.0022352, 0.0011064},
  {-0.040809, 0.005505, 0.024363, 0.012782, 0.02405, 0.0101, 0.0062457, -0.027447, -0.06594, -0.05764, 0.038364, 0.11095, 0.12952, 0.0007701, -0.040832, -0.041355, -0.044204, -0.011847, 0.0049567, -0.0048233, 0.0085083, -0.00012422, 0.0055881, -0.00020897, 0.32549, -0.0067952, -0.65073, 0.2, 0.34389, 0.15841, -0.063218, -0.24161, -0.21343, 0.035719, 0.23975, 0.18502, -0.062155, -0.16352, -0.086189, 0.0018734, 0.014206, 0.0040145, 0.0068032, -0.0076871, -0.0062234, 0.010804, 0.001283, 0.0023104},
  {-0.05637, -0.066653, -0.0093011, -0.0043755, -0.022457, 0.005754, 0.011395, -0.0085358, -0.060415, -0.1334, -0.175, -0.086861, 0.03569, 0.071636, -0.026738, -0.0023642, -0.031461, -0.026855, -0.026132, -0.011598, -0.0054636, -0.0074788, -0.0038214, 0.0027378, 0.54348, 0.3507, 0.14314, -0.38689, -0.040464, 0.22168, 0.2355, 0.054139, -0.20891, -0.30112, -0.13383, 0.13468, 0.1672, 0.13089, -0.0435, -0.064361, -0.012027, 0.004043, 0.02665, 0.0167, 0.024014, 0.021225, 0.022623, 0.016797}
  };
  static constexpr double tilt[][3]={
  {-5.2911e-08, -9.2481e-08, 1.1101e-06},
  {-5.5986e-08, -7.7614e-08, 9.4413e-07},
  {-6.1964e-08, -9.4998e-08, 1.2267e-06},
  {-6.3934e-08, -1.3863e-07, 1.7646e-06},
  {-7.4129e-08, -1.2405e-07, 1.6183e-06},
  {-1.0119e-07, -1.0797e-06, 1.4356e-05},
  {-1.0375e-07, -9.7274e-07, 1.3117e-05},
  {-1.1103e-07, -8.5715e-07, 1.1499e-05},
  {-1.2037e-07, -7.5502e-07, 1.0087e-05},
  {-1.3571e-07, -6.6037e-07, 8.7668e-06},
  {-1.5073e-07, -5.7127e-07, 7.5285e-06},
  {-1.6701e-07, -4.9138e-07, 6.4404e-06},
  {-1.8436e-07, -4.2252e-07, 5.4977e-06},
  {-1.9722e-07, -3.6479e-07, 4.689e-06},
  {-2.204e-07, -3.1149e-07, 4.0042e-06},
  {-2.4445e-07, -2.6601e-07, 3.434e-06},
  {-2.6311e-07, -2.3103e-07, 2.9678e-06},
  {-3.149e-07, -8.5165e-07, 1.1123e-05},
  {-3.4865e-07, -7.3893e-07, 9.554e-06},
  {-3.7951e-07, -6.4433e-07, 8.2111e-06},
  {-4.1805e-07, -5.5641e-07, 7.0435e-06},
  {-4.5712e-07, -4.8065e-07, 6.0831e-06},
  {-5.0088e-07, -4.1715e-07, 5.2731e-06},
  {-5.469e-07, -3.6493e-07, 4.6153e-06},
  {-6.4236e-07, -8.8721e-07, 1.1176e-05},
  {-7.0099e-07, -7.7905e-07, 9.6754e-06},
  {-7.69e-07, -6.8273e-07, 8.4057e-06},
  {-8.3683e-07, -6.0067e-07, 7.3552e-06},
  {-9.1489e-07, -5.2503e-07, 6.5082e-06},
  {-1.0636e-06, -1.0155e-06, 1.2323e-05},
  {-1.1651e-06, -8.9333e-07, 1.077e-05},
  {-1.2652e-06, -7.9277e-07, 9.5538e-06},
  {-1.3885e-06, -6.9519e-07, 8.507e-06},
  {-1.601e-06, -1.1579e-06, 1.3714e-05},
  {-1.7469e-06, -1.0286e-06, 1.2207e-05},
  {-1.9032e-06, -9.1803e-07, 1.1028e-05},
  {-2.1877e-06, -1.3712e-06, 1.6097e-05},
  {-2.3803e-06, -1.2204e-06, 1.4403e-05},
  {-2.5907e-06, -1.083e-06, 1.31e-05},
  {-2.97e-06, -1.5132e-06, 1.7774e-05},
  {-3.2435e-06, -1.3453e-06, 1.6126e-05},
  {-3.6797e-06, -1.7802e-06, 2.0783e-05},
  {-3.9793e-06, -1.5837e-06, 1.8895e-05},
  {-4.5347e-06, -2.0021e-06, 2.3496e-05},
  {-4.9415e-06, -1.7739e-06, 2.1563e-05},
  {-5.5541e-06, -2.1668e-06, 2.5773e-05},
  {-6.0387e-06, -1.907e-06, 2.3911e-05},
  {-6.8604e-06, -2.2616e-06, 2.7883e-05},
  {-7.6704e-06, -2.6509e-06, 3.1864e-05},
  {-8.3367e-06, -2.3265e-06, 2.9845e-05},
  {-9.3249e-06, -2.6537e-06, 3.3506e-05},
  {-1.0523e-05, -2.9546e-06, 3.7208e-05},
  {-1.1886e-05, -3.1849e-06, 4.0687e-05},
  {-1.3107e-05, -3.5031e-06, 4.4463e-05},
  {-1.477e-05, -3.6575e-06, 4.7623e-05},
  {-1.6366e-05, -3.8193e-06, 5.0782e-05},
  {-1.8349e-05, -3.8717e-06, 5.3118e-05},
  {-2.0191e-05, -3.842e-06, 5.5565e-05},
  {-2.2743e-05, -3.7202e-06, 5.7434e-05},
  {-2.5756e-05, -4.2143e-06, 6.5017e-05},
  {-2.8573e-05, -3.803e-06, 6.6412e-05},
  {-3.1525e-05, -3.4128e-06, 6.7722e-05},
  {-3.5533e-05, -3.0912e-06, 7.3837e-05},
  {-4.0883e-05, -3.1817e-06, 7.9328e-05},
  {-4.5956e-05, -1.7845e-06, 8.4349e-05},
  {-4.9524e-05, -7.0816e-07, 8.4405e-05},
  {-5.5394e-05, -2.5724e-07, 9.0342e-05},
  {-6.1308e-05, 2.462e-06, 9.4877e-05},
  {-6.7818e-05, 4.2621e-06, 9.9156e-05},
  {-7.3475e-05, 4.6896e-06, 0.00010756},
  {-8.2601e-05, 9.6332e-06, 0.00011644},
  {-9.2787e-05, 1.2852e-05, 0.00012678},
  {-9.6981e-05, 1.2639e-05, 0.00013735},
  {-0.0001079, 1.8098e-05, 0.00015769},
  {-0.00011898, 2.3002e-05, 0.00016705},
  {-0.00012634, 2.1144e-05, 0.00018149},
  {-0.00013244, 1.8303e-05, 0.00020958},
  {-0.00014236, 2.5753e-05, 0.00022947},
  {-0.00016223, 3.2072e-05, 0.00023206},
  {-0.00017144, 2.8701e-05, 0.00023761},
  {-0.00017859, 1.7249e-05, 0.0002707},
  {-0.00018185, 2.5148e-05, 0.00029569},
  {-0.0002109, 7.0978e-05, 0.00030764},
  {-0.00022756, 7.1723e-05, 0.00027744},
  {-0.00023601, 4.1831e-05, 0.00024829},
  {-0.00018264, -1.7657e-05, 0.00032312},
  {-0.00014471, 3.7956e-05, 0.0003795},
  {-0.0001297, 0.00012477, 0.00038084},
  {-0.00011126, 0.00014287, 0.00036081},
  {-5.2226e-05, 6.4451e-05, 0.00045785},
  {3.7283e-05, 7.5863e-05, 0.00068019},
  {2.7702e-05, 9.2563e-05, 0.00067746},
  {2.0711e-05, 0.00043548, 0.00079062},
  {-0.00020235, 0.00098808, 0.00047328},
  {-0.00058177, 0.0011527, -0.00034392},
  {-0.00057295, 0.0010883, -0.00036676},
  {-0.0007333, 0.00024519, -0.0010527},
  {-0.00033729, -0.0011593, -0.00069569},
  {0.00076662, -0.0024131, -0.00059071},
  {0.0021508, -0.0022098, 0.0016079},
  {0.0024203, -0.001968, 0.0018004},
  {0.0021745, 0.00064641, 0.0017495},
  {0.0018086, 0.0014146, 0.001344},
  {-0.00079341, 0.0019188, 0.0023125},
  {-0.00032684, 0.0015737, -0.00069096},
  {-0.0017765, 0.0014595, 0.00063395},
  {-0.0020991, -7.5982e-05, 0.0005311},
  {-0.0018838, -0.00090893, -0.00045069},
  {-0.0020941, -0.00030269, 0.00060725},
  {-0.00036713, -0.0008135, 0.00032894},
  {-0.00040014, -0.0008862, 0.00033981},
  {-0.0003966, -0.000922, 0.00040337},
  {-0.00039836, -0.00097174, 0.00046104},
  {0.0030847, 0.0013508, -0.0004909},
  {0.0030105, 0.0012236, -0.00060118},
  {0.0028538, 0.00093588, -0.00083295},
  {0.002096, -0.00047999, -0.0016722},
  {0.00028646, -7.8853e-05, -0.00033824},
  {-6.3069e-05, -7.5157e-05, 6.6899e-06},
  {-4.4676e-05, -5.2552e-05, 5.9063e-06},
  {-2.9628e-05, -3.5251e-05, 4.2365e-06},
  {-1.847e-05, -2.2204e-05, 2.819e-06},
  {-1.0584e-05, -1.2837e-05, 1.7191e-06},
  {-5.3335e-06, -6.5604e-06, 9.3394e-07},
  {-2.2331e-06, -2.7564e-06, 4.0178e-07},
  {1.307e-06, -6.776e-07, -1.1378e-06},
  {4.7861e-08, -2.6134e-08, -3.3569e-08},
  {6.4171e-09, -5.2778e-09, -9.8675e-09}
  };
  for(int h=0;h<24;h++){
   std::complex<double> z{};
   for(int j=0;j<3;j++)z+=tilt[band][j]*std::complex<double>(response[j][h],response[j][h+24]);
   a[h+2]+=z; a[4094-h]=std::conj(a[h+2]);
  }
  inverse(a);
  for(int i=0;i<4096;i++){double value=a[i].real(),delta=i==4095?value-a[0].real():a[i+1].real()-value;if(nativeGrid){double v=std::round(value*1000000.),n=std::round(a[(i+1)&4095].real()*1000000.);double slope=i==4095?v-n:n-v;bands_[band][i]={float(v/1000000.),float(slope/1000000.)};}else bands_[band][i]={float(value),float(delta)};}
 }ready_=true;return true;}
 bool ready()const{return ready_;}
 // Preserve a signed interpolation fraction across native adjacent-band addressing.
 const float* bandPairs(int band)const{return &bands_[band][0].value;} /* {value,slope} pairs, 4096 per band */
 float samplePoint(int index,float fraction,int band)const{const auto&p=bands_[band][index&4095];float delta=p.slope*fraction;return p.value+delta;}
 float sampleRaw(float phase,int band,int shift=0)const{int raw=int(phase),index=((raw&4095)+(shift&4095))&4095;const auto&p=bands_[band][index];float delta=p.slope*(phase-float(raw));return p.value+delta;}
};
}



// ---- wave_band_selection.h ----

namespace spirebridge {
struct WaveBandSelection {int first,second;float weight;};
// Measured selected-wave controls at48k. Caller supplies clamped integer MIDI.
// Decimal interpolation weights are deliberate; do not replace by twelfths.
inline WaveBandSelection selectWaveBands(int midi){
 if(midi<48)return {0,0,0};
 if(midi>=120)return {7,0,0};
 constexpr float weights[]={1,.9167f,.8333f,.75f,.6667f,.5833f,.5f,.4167f,.3333f,.25f,.1667f,.0833f};
 int band=1+(midi-48)/12;return {band,band-1,weights[(midi-48)%12]};
}
}




// ---- saw_pwm_sample.h ----



#include <cmath>
namespace spirebridge {
// Stationary SawPWM sample arithmetic only. Cache,fade and trigger owner separate.
inline bool sawPWMSample(const PrimaryWaveBank&primary,const HarmonicWave&selected,
 float phase,int primaryBand,WaveBandSelection bands,int multiplier,int pulseShift,
 float width,float mix,float&out,const float*sharedEnvelope=nullptr){
 if(!primary.ready()||selected.wave()<0||!std::isfinite(phase)||phase<0||phase>=4096||
 primaryBand<0||primaryBand>127||bands.first<0||bands.first>7||bands.second<0||bands.second>7||
 !std::isfinite(bands.weight)||bands.weight<0||bands.weight>1||
 multiplier<1||multiplier>4||pulseShift<0||pulseShift>8192||(pulseShift&1)||
 !std::isfinite(width)||width<0||width>1||!std::isfinite(mix)||mix<0||mix>1)return false;
 float envelope=sharedEnvelope?*sharedEnvelope:primary.sampleRaw(phase,primaryBand)+.7f;
 float q=phase*float(multiplier);while(q>4096.f)q+=-4096.f;
 float pulse=primary.sampleRaw(q,primaryBand);pulse-=primary.sampleRaw(q,primaryBand,-pulseShift/2);
 float inverse=1.f-width;float signal=inverse*1.3f;signal+=pulse;
 signal*=envelope;out=inverse*-.8f;out+=signal;
 if(mix!=0.f){float wave=selected.sampleRaw(q,bands.first,-pulseShift/2);
 if(bands.weight!=0.f){wave*=1.f-bands.weight;float other=selected.sampleRaw(q,bands.second,-pulseShift/2);other*=bands.weight;wave+=other;}
 wave-=out;wave*=mix;out+=wave;}
 return std::isfinite(out);
}
}



// ---- native_wave_window.h ----



namespace spirebridge {
// Native PM wraps once,so deep modulation may read adjacent mip banks/waves.
// An owner prepares immutable neighbours offRT;unknown data after wave48 is refused.
class NativeWaveWindow {
 const HarmonicWave*wave_=nullptr,*previous_=nullptr,*next_=nullptr;const PrimaryWaveBank*primary_=nullptr;
 public:
 bool bind(const HarmonicWave&wave,const HarmonicWave*previous,const HarmonicWave*next,const PrimaryWaveBank*primary){
 if(wave.wave()<0||(previous&&previous->wave()!=wave.wave()-1)||(next&&next->wave()!=wave.wave()+1)||(primary&&!primary->ready()))return false;
 wave_=&wave;previous_=previous;next_=next;primary_=primary;return true;
 }
 const HarmonicWave*wave()const{return wave_;}
 SPIREBRIDGE_FORCE_INLINE bool sample(float raw,int band,float&out)const{
 if(!wave_||!std::isfinite(raw)||raw< -32768||raw>32768||band<0||band>7)return false;
 int index=int(raw),offset=index>=0?index/4096:(index-4095)/4096;int target=band+offset;float fraction=raw-float(index);index&=4095;
 if(wave_->wave()==48&&target==8&&index==0&&fraction==0){out=0;return true;} // measured flushed-subnormal terminal sentinel
 if(target>=0&&target<8)out=wave_->samplePoint(index,fraction,target);
 else if(target<0&&target>=-8){if(previous_)out=previous_->samplePoint(index,fraction,target+8);else if(wave_->wave()==0&&primary_)out=primary_->samplePoint(index,fraction,target+128);else return false;}
 else if(target>=8&&target<16&&next_)out=next_->samplePoint(index,fraction,target-8);
 else return false;
 return std::isfinite(out);
 }
};
}



// ---- oscillator_phase_input.h ----


namespace spirebridge {
// A phase is generated only AFTER a reader accepts the trigger. All readers of
// an OSC share one pool; caller must preserve native full-component block order.
struct OscillatorPhaseInput {
 PhaseStartMode mode=PhaseStartMode::Fixed;float base=0;int slot=0,count=1;PhasePool*pool=nullptr;bool fresh=true,antiClick=false;float elapsed=0;
 void remember(const float*phase)const{if(pool)pool->setReference(slot,phase);}
 bool next(float current,float&out)const{
  if(count<1||count>9||slot<0||slot>=count)return false;
  if(mode==PhaseStartMode::Fixed)out=fixedPhaseStart(base,slot,count);
  else if(mode==PhaseStartMode::FreeRun)out=current;
  else if(mode==PhaseStartMode::Pool&&pool)out=pool->draw();
  else if(mode==PhaseStartMode::Coherent&&pool&&std::isfinite(elapsed)&&elapsed>=0)out=pool->coherent(slot,elapsed);
  else return false;
  return std::isfinite(out)&&out>=0&&out<4096;
 }
};
}


namespace spirebridge {
// Immutable prepared waves must outlive this reader, including its old fade.
// Native357ad0 selected-wave reader; no unison or phase-pool owner policy.
class SelectedWave {
 struct ReadState {const HarmonicWave*wave=nullptr;WaveBandSelection bands{0,0,0};int primaryBand=0;const NativeWaveWindow*window=nullptr;};
 const PrimaryWaveBank*primary_=nullptr;const NativeWaveWindow*window_=nullptr;float stepScale_=1,sampleRate_=0;
 ReadState current_,old_;const HarmonicWave*cachedWave_=nullptr;
 float phase_=0,step_=0,oldPhase_=0,oldStep_=0,weight_=0,fadeRate_=0;
 int pitchIndex_=0;bool active_=false,pending_=false,antiClick_=false,waveCacheTracking_=true,processed_=false;
 template<bool Checked=true> SPIREBRIDGE_FORCE_INLINE static bool sample(const ReadState&s,float phase,float modulation,float&out,int indexShift,const PrimaryWaveBank*primary,float amount,float mix,const NativeWaveWindow*window){
  float lookup=modulation+phase;if(lookup>4096)lookup=lookup+-4096.f;if(lookup<0)lookup=lookup+4095.f;
  float base=0;if(primary){base=primary->sampleRaw(lookup,s.primaryBand);if(amount!=0){float shifted=primary->sampleRaw(lookup,s.primaryBand,indexShift)*amount;base=base-shifted;}if(mix==0){out=base;return true;}}
  if(!s.wave)return false;auto read=[&](int band,float&value){if constexpr(!Checked){if(!window){value=s.wave->sampleNativeRawUnchecked(lookup,band,indexShift);return true;}}return window?(window->wave()==s.wave&&indexShift==0&&window->sample(lookup,band,value)):s.wave->sampleNativeRaw(lookup,band,value,indexShift);};
  if(!read(s.bands.first,out))return false;
  if(s.bands.weight!=0){float second;if(!read(s.bands.second,second))return false;out=out*(1.f-s.bands.weight);second=second*s.bands.weight;out=second+out;}
  if(primary){out=out-base;out=out*mix;out=out+base;}
  return true;
 }
 template<bool PWM,bool Checked=true> static bool sampleMode(const ReadState&s,float phase,float modulation,float&out,int indexShift,const PrimaryWaveBank*primary,float amount,float mix,int multiplier,float pwmEnvelope,const NativeWaveWindow*window){
  if constexpr(PWM){return primary&&s.wave&&sawPWMSample(*primary,*s.wave,phase,s.primaryBand,s.bands,multiplier,indexShift*2,amount,mix,out,&pwmEnvelope);}
  else return sample<Checked>(s,phase,modulation,out,indexShift,primary,amount,mix,window);
 }
 void applyPending(){if(pending_){if(!active_&&antiClick_){oldPhase_=phase_;oldStep_=step_;weight_=1;active_=true;}pending_=false;}}
 public:
 bool prepare(const HarmonicWave&wave,float phase,bool antiClick,float sampleRate=48000){
  if(wave.wave()<0||!std::isfinite(phase)||phase<0||phase>=4096||(!std::isfinite(sampleRate)||sampleRate<32000||sampleRate>192000))return false;
  primary_=nullptr;window_=nullptr;stepScale_=1;sampleRate_=sampleRate;waveCacheTracking_=true;current_={&wave,{0,0,0},0};old_=current_;cachedWave_=nullptr;phase_=phase;step_=oldPhase_=oldStep_=weight_=0;pitchIndex_=0;active_=pending_=false;antiClick_=antiClick;processed_=false;fadeRate_=220.5f/sampleRate;return true;
 }
 // Configure bindings only before audio processing;owners keep immutable models alive.
 bool bindWindow(const NativeWaveWindow*window){if(window&&window->wave()!=current_.wave)return false;window_=window;current_.window=old_.window=window;return true;}
 // Old/current views retain their borrowed immutable window during a wave fade.
 void primeColdWave(const HarmonicWave&wave){if(!processed_){current_.wave=old_.wave=&wave;current_.window=old_.window=window_;}}
 bool setDesiredWindow(const NativeWaveWindow*window){window_=window;return true;}
 bool bindPitchScale(float scale){if(!std::isfinite(scale)||scale<=0||scale>1)return false;stepScale_=scale;return true;}
 // Live Anticlick (public 722): used by the next trigger / wave-cache transition.
 void setAntiClick(bool a){antiClick_=a;}
 bool bindPrimary(const PrimaryWaveBank*primary){if(primary&&!primary->ready())return false;primary_=primary;return true;}
 bool reset(float phase){if(!std::isfinite(phase)||phase<0||phase>=4096)return false;phase_=phase;active_=false;weight_=0;return true;}
 void beginBlock(){pending_=false;}
 bool trigger(float phase,bool fresh,bool resetPhase=true){
  applyPending();if(active_)return true;if(!resetPhase)phase=phase_;
  if(!std::isfinite(phase)||phase<0||phase>=4096)return false;
  if(antiClick_){oldPhase_=phase_;oldStep_=step_;old_=current_;weight_=1;active_=!fresh;}
  phase_=phase;return true;
 }
 void setWaveCacheTracking(bool enabled){waveCacheTracking_=enabled;}
 bool syncResetCurrent(){applyPending();phase_=0;return true;}
 bool triggerFrom(const OscillatorPhaseInput&input){applyPending();if(active_)return true;float raw;if(!input.next(phase_,raw))return false;if(!trigger(raw,input.fresh))return false;input.remember(&phase_);return true;}
 float phaseRaw()const{return phase_;}float oldPhaseRaw()const{return oldPhase_;}
 float fadeWeight()const{return weight_;}bool fading()const{return active_;}
 private:
 template<bool PWM,bool Checked=true> SPIREBRIDGE_FORCE_INLINE bool processMode(const HarmonicWave&desired,float pitch,float modulation,const PitchLookup&lookup,float&out,int indexShift,float amount,float mix,int multiplier){
  int index;
  if constexpr(Checked){if(desired.wave()<0||lookup.sampleRate()!=sampleRate_||!PitchLookup::index(pitch,index)||!std::isfinite(modulation)||!std::isfinite(amount)||!std::isfinite(mix)||amount<0||amount>1||mix<0||mix>1||(!primary_&&mix!=1)||(window_&&window_->wave()!=&desired))return false;}
  else index=int(pitch*2560.f+.5f)>>1; // caller validated the whole block (blockReady + finite pitch in [0,127], controls in range)
  processed_=true;applyPending();float pwmEnvelope=0;if constexpr(PWM){if(!primary_)return false;pwmEnvelope=primary_->sampleRaw(phase_,current_.primaryBand)+.7f;}if(!sampleMode<PWM,Checked>(current_,phase_,modulation,out,indexShift,primary_,amount,mix,multiplier,pwmEnvelope,current_.window))return false;
  if(index!=pitchIndex_){current_={&desired,selectWaveBands(int(pitch)),primary_?int(pitch):current_.primaryBand,window_};step_=stepScale_*lookup.atIndex(index);pitchIndex_=index;}
  phase_=phase_+step_;if(phase_>=4096){phase_=phase_+-4096.f;if(waveCacheTracking_&&cachedWave_!=&desired){old_=current_;current_.wave=&desired;current_.window=window_;auto bands=selectWaveBands(int(pitch));current_.bands.first=bands.first;current_.bands.second=bands.second;cachedWave_=&desired;pending_=true;}}
  if(active_){float previous;if(!sampleMode<PWM,Checked>(old_,oldPhase_,modulation,previous,indexShift,primary_,amount,mix,multiplier,pwmEnvelope,old_.window))return false;out=out*(1.f-weight_);previous=previous*weight_;out=previous+out;oldPhase_=oldPhase_+oldStep_;if(oldPhase_>=4096)oldPhase_=oldPhase_+-4096.f;weight_=weight_-fadeRate_;if(weight_<=0)active_=false;}
  return true;
 }
 public:
 // Same reader recurrence for a steady block. Caller excludes phase triggers.
 // If pitch/cache/fade state changes, leave everything untouched and fall back.
 bool trySteadyBlock(const HarmonicWave&desired,const float*pitch,const float*modulation,
                     const PitchLookup&lookup,float*out,int frames,bool&handled){
  handled=false;if(!pitch||!out||frames<1||frames>512)return false;
  if(primary_||active_||pending_||current_.wave!=&desired||cachedWave_!=&desired||
     current_.window!=window_||lookup.sampleRate()!=sampleRate_)return true;
  if(window_&&window_->wave()!=&desired)return true;
  int firstIndex;if(!PitchLookup::index(pitch[0],firstIndex)||firstIndex!=pitchIndex_)return true;
  bool constantPitch=true;for(int i=1;i<frames;i++)if(pitch[i]!=pitch[0]){constantPitch=false;break;}
  if(!constantPitch)for(int i=1;i<frames;i++){int index;if(!PitchLookup::index(pitch[i],index)||index!=pitchIndex_)return true;}
  handled=true;processed_=true;float phase=phase_;
  // No phase modulation/window: prepared phase and bands already satisfy the
  // raw reader bounds. Hoist invariant dispatch, keeping interpolation order.
  if(!modulation&&!current_.window){
   const auto bands=current_.bands;const auto*wave=current_.wave;
   for(int i=0;i<frames;i++){
    out[i]=wave->sampleRaw(phase,bands.first);
    if(bands.weight!=0){float second=wave->sampleRaw(phase,bands.second);out[i]=out[i]*(1.f-bands.weight);second=second*bands.weight;out[i]=second+out[i];}
    phase=phase+step_;if(phase>=4096)phase=phase+-4096.f;
   }
   phase_=phase;return true;
  }
  for(int i=0;i<frames;i++){
   float pm=modulation?modulation[i]:0;
   if(!std::isfinite(pm)||!sample(current_,phase,pm,out[i],0,nullptr,0,1,current_.window)){phase_=phase;return false;}
   phase=phase+step_;if(phase>=4096)phase=phase+-4096.f;
  }
  phase_=phase;return true;
 }
 // Steady block for ClassicSelected (no trigger in the block, caller-validated controls): no fade, no pending cache switch,
 // no window, pitch index constant. Same per-sample reads and recurrence as processMode<false,false>; returns false
 // (state untouched) when the block is not steady.
 bool steadyBlock(const HarmonicWave&desired,const float*midi,const int*shift,const float*amount,const float*mix,float mixConstant,float*out,int frames,const PitchLookup&lookup){
  if(active_||pending_||window_||current_.window||lookup.sampleRate()!=sampleRate_||(waveCacheTracking_&&cachedWave_!=&desired)||desired.wave()<0)return false;
  {int differ=0;const int target=pitchIndex_;for(int i=0;i<frames;i++)differ|=(int(midi[i]*2560.f+.5f)>>1)!=target;if(differ)return false;}
  processed_=true;float phase=phase_;const float step=step_;const ReadState s=current_;const PrimaryWaveBank*primary=primary_;
#if defined(__SSE2__)
  /* Same reads as sample<false>() with modulation 0 and no window (lookup = phase in [0,4096); shift 0 and the native
     index path coincide there), four samples per SSE2 step; per-lane IEEE operations unchanged. */
  if(s.wave){alignas(16) float ph[256];alignas(16) int raw[256];
   for(int i=0;i<frames;i++){ph[i]=0.f+phase;phase=phase+step;if(phase>=4096)phase=phase+-4096.f;}
   const float*w1=s.wave->bandPairs(s.bands.first),*w2=s.wave->bandPairs(s.bands.second);const float weight=s.bands.weight;
   const float*pb=primary?primary->bandPairs(s.primaryBand):nullptr;
   int i=0;
   for(;i+4<=frames;i+=4){const __m128 P=_mm_load_ps(ph+i);const __m128i R=_mm_cvttps_epi32(P);_mm_store_si128((__m128i*)(raw+i),R);const __m128 fr=_mm_sub_ps(P,_mm_cvtepi32_ps(R));
    auto read=[&](const float*t,const int*sh)->__m128{alignas(16) float v[4],sl[4];for(int j=0;j<4;j++){const int idx=((raw[i+j]&4095)+((sh?sh[j]:0)&4095))&4095;v[j]=t[2*idx];sl[j]=t[2*idx+1];}
     return _mm_add_ps(_mm_load_ps(v),_mm_mul_ps(_mm_load_ps(sl),fr));};
    __m128 base=_mm_setzero_ps();alignas(16) float mixv[4];for(int j=0;j<4;j++)mixv[j]=mix?mix[i+j]:mixConstant;const __m128 M=_mm_load_ps(mixv);
    const __m128 mixZero=_mm_cmpeq_ps(M,_mm_setzero_ps());
    if(pb){base=read(pb,nullptr);const __m128 A=_mm_loadu_ps(amount+i);const __m128 shifted=_mm_mul_ps(read(pb,shift+i),A);const __m128 nz=_mm_cmpneq_ps(A,_mm_setzero_ps());
     base=_mm_or_ps(_mm_and_ps(nz,_mm_sub_ps(base,shifted)),_mm_andnot_ps(nz,base));}
    __m128 o=read(w1,shift+i);
    if(weight!=0){const __m128 W=_mm_set1_ps(weight);o=_mm_mul_ps(o,_mm_set1_ps(1.f-weight));const __m128 second=_mm_mul_ps(read(w2,shift+i),W);o=_mm_add_ps(second,o);}
    if(pb){o=_mm_sub_ps(o,base);o=_mm_mul_ps(o,M);o=_mm_add_ps(o,base);o=_mm_or_ps(_mm_and_ps(mixZero,base),_mm_andnot_ps(mixZero,o));}
    _mm_storeu_ps(out+i,o);}
   for(;i<frames;i++)if(!sample<false>(s,ph[i],0,out[i],shift[i],primary,amount[i],mix?mix[i]:mixConstant,nullptr)){phase_=ph[i];return false;}
   phase_=phase;return true;}
#endif
  for(int i=0;i<frames;i++){if(!sample<false>(s,phase,0,out[i],shift[i],primary,amount[i],mix?mix[i]:mixConstant,nullptr)){phase_=phase;return false;}phase=phase+step;if(phase>=4096)phase=phase+-4096.f;}
  phase_=phase;return true;
 }
 // Preconditions of trySteadyBlock's unmodulated window-free path (state untouched).
 bool steadyRawReady(const HarmonicWave&desired,const float*pitch,const PitchLookup&lookup,int frames)const{
  if(!pitch||frames<1||frames>512||primary_||active_||pending_||current_.wave!=&desired||cachedWave_!=&desired||current_.window||window_||lookup.sampleRate()!=sampleRate_)return false;
  int firstIndex;if(!PitchLookup::index(pitch[0],firstIndex)||firstIndex!=pitchIndex_)return false;
  for(int i=1;i<frames;i++)if(pitch[i]!=pitch[0]){int index;if(!PitchLookup::index(pitch[i],index)||index!=pitchIndex_)return false;}
  return true;
 }
 // Two ready readers advanced in one loop: each keeps exactly trySteadyBlock's raw recurrence; the independent phase
 // chains overlap in the pipeline.
 static void steadyRawPair(SelectedWave&a,float*outA,SelectedWave&b,float*outB,int frames){
  a.processed_=b.processed_=true;float pa=a.phase_,pb=b.phase_;const float sa=a.step_,sb=b.step_;
  const auto ba=a.current_.bands,bb=b.current_.bands;const auto*wa=a.current_.wave,*wb=b.current_.wave;
  for(int i=0;i<frames;i++){
   float oa=wa->sampleRaw(pa,ba.first);if(ba.weight!=0){float second=wa->sampleRaw(pa,ba.second);oa=oa*(1.f-ba.weight);second=second*ba.weight;oa=second+oa;}
   float ob=wb->sampleRaw(pb,bb.first);if(bb.weight!=0){float second=wb->sampleRaw(pb,bb.second);ob=ob*(1.f-bb.weight);second=second*bb.weight;ob=second+ob;}
   outA[i]=oa;outB[i]=ob;pa=pa+sa;if(pa>=4096)pa=pa+-4096.f;pb=pb+sb;if(pb>=4096)pb=pb+-4096.f;}
  a.phase_=pa;b.phase_=pb;
 }
 bool process(const HarmonicWave&desired,float pitch,float modulation,const PitchLookup&lookup,float&out,int indexShift=0,float amount=0,float mix=1){return processMode<false>(desired,pitch,modulation,lookup,out,indexShift,amount,mix,1);}
 // Block-validated variant for ClassicSelected: same arithmetic, the per-sample guards were checked once for the block.
 SPIREBRIDGE_FORCE_INLINE bool processValidated(const HarmonicWave&desired,float pitch,const PitchLookup&lookup,float&out,int indexShift,float amount,float mix){return processMode<false,false>(desired,pitch,0,lookup,out,indexShift,amount,mix,1);}
 SPIREBRIDGE_FORCE_INLINE bool processValidatedModulated(const HarmonicWave&desired,float pitch,float modulation,const PitchLookup&lookup,float&out){return processMode<false,false>(desired,pitch,modulation,lookup,out,0,0,1,1);}
 static bool validPitches(const float*p,int n){for(int i=0;i<n;i++)if(!(p[i]>=0&&p[i]<128))return false;return true;}
 bool blockReady(const HarmonicWave&desired,const PitchLookup&lookup)const{return desired.wave()>=0&&lookup.sampleRate()==sampleRate_&&!(window_&&window_->wave()!=&desired);}
 bool hasPrimary()const{return primary_!=nullptr;}
 bool processPWM(const HarmonicWave&desired,float pitch,const PitchLookup&lookup,float&out,int pulseShift,float width,float mix,int multiplier){return processMode<true>(desired,pitch,0,lookup,out,pulseShift,width,mix,multiplier);}
};
}


#include <algorithm>
namespace spirebridge {
// Scoped Classic primary/WT blend,count1; shared owner supplies MIDI phase policy.
class ClassicSelected {
 SelectedWave source_;const HarmonicWave*wave_=nullptr;const PrimaryWaveBank*preparedPrimary_=nullptr;
 public:
 bool selectWave(const HarmonicWave&wave){if(!wave_||wave.wave()<0)return false;wave_=&wave;source_.primeColdWave(wave);return true;}
 bool prepare(const HarmonicWave&wave,const PrimaryWaveBank*primary,bool antiClick,float sampleRate=48000){wave_=&wave;preparedPrimary_=primary;return source_.prepare(wave,0,antiClick,sampleRate)&&source_.bindPrimary(primary);}
 // Borrowed binding only: pure settled WT avoids a needless subtract/add roundtrip.
 bool usePrimary(bool active){return source_.bindPrimary(active?preparedPrimary_:nullptr);}
 void setAntiClick(bool a){source_.setAntiClick(a);}
 void beginBlock(){source_.beginBlock();}
 bool reset(float phase){return source_.reset(phase);}
 bool trigger(float phase,bool fresh,bool resetPhase){return source_.trigger(phase,fresh,resetPhase);}
 float phaseRaw()const{return source_.phaseRaw();}
 bool process(float pitch,float tuning,float amount,float width,float mix,const PitchLookup&lookup,float&out,bool invalidPitch=false){
  if(!wave_||!std::isfinite(pitch)||!std::isfinite(tuning)||!std::isfinite(width)||width<0||width>1)return false;
  float midi=pitch*127.f;midi=midi+tuning;midi=invalidPitch?0.f:std::clamp(midi,0.f,127.f);int offset=int(width*4096.f);
  return source_.process(*wave_,midi,0,lookup,out,offset,amount,mix);
 }
 bool renderBlock(const float*pitch,const float*amount,const float*width,float tuning,float mix,const int*triggers,int frames,const OscillatorPhaseInput&phase,const PitchLookup&lookup,float*out,bool trackWaveCache=true,const float*mixByFrame=nullptr,const bool*invalidPitch=nullptr){
  if(!pitch||!amount||!width||!triggers||!out||frames<1||frames>256)return false;source_.setWaveCacheTracking(trackWaveCache);beginBlock();
  // Fast path: validate the block once, then the same per-sample arithmetic without repeated guards (bit-identical).
  bool fast=wave_&&std::isfinite(tuning)&&source_.blockReady(*wave_,lookup);const bool primary=source_.hasPrimary();
  if(fast){bool ok=true; /* branch-free block validation (same predicate) */
   if(mixByFrame){for(int i=0;i<frames;i++){const float m=mixByFrame[i],a=amount[i],w=width[i],p=pitch[i];ok&=(p-p==0)&(w>=0)&(w<=1)&(a>=0)&(a<=1)&(m>=0)&(m<=1)&(primary|(m==1));}}
   else{const bool mixOk=mix>=0&&mix<=1&&(primary||mix==1);for(int i=0;i<frames;i++){const float a=amount[i],w=width[i],p=pitch[i];ok&=(p-p==0)&(w>=0)&(w<=1)&(a>=0)&(a<=1);}ok&=mixOk;}
   fast=ok;}
  if(fast){int anyTrigger=0;for(int i=0;i<frames;i++)anyTrigger|=triggers[i]==1;
   if(!anyTrigger){float midi[256];int shift[256];for(int i=0;i<frames;i++){float m=pitch[i]*127.f;m=m+tuning;midi[i]=invalidPitch&&invalidPitch[i]?0.f:std::clamp(m,0.f,127.f);shift[i]=int(width[i]*4096.f);}
    if(source_.steadyBlock(*wave_,midi,shift,amount,mixByFrame,mix,out,frames,lookup))return true;}
   for(int i=0;i<frames;i++){if(triggers[i]==1&&!source_.triggerFrom(phase))return false;
    float midi=pitch[i]*127.f;midi=midi+tuning;midi=invalidPitch&&invalidPitch[i]?0.f:std::clamp(midi,0.f,127.f);int offset=int(width[i]*4096.f);
    if(!source_.processValidated(*wave_,midi,lookup,out[i],offset,amount[i],mixByFrame?mixByFrame[i]:mix))return false;}return true;}
  for(int i=0;i<frames;i++){if(triggers[i]==1&&!source_.triggerFrom(phase))return false;if(!process(pitch[i],tuning,amount[i],width[i],mixByFrame?mixByFrame[i]:mix,lookup,out[i],invalidPitch&&invalidPitch[i]))return false;}return true;
 }

};
}



// ---- saw_pwm.h ----

#include <algorithm>
namespace spirebridge {
// Family4;shared reader preserves cached bands,fades and perOSC phase-pool ownership.
class SawPWM {
 SelectedWave source_;const HarmonicWave*wave_=nullptr;
 public:
 void setAntiClick(bool a){source_.setAntiClick(a);}
 bool selectWave(const HarmonicWave&wave){if(!wave_||wave.wave()<0)return false;wave_=&wave;source_.primeColdWave(wave);return true;}
 bool prepare(const HarmonicWave&wave,const PrimaryWaveBank&primary,bool antiClick,float sampleRate=48000){wave_=&wave;return source_.prepare(wave,0,antiClick,sampleRate)&&source_.bindPrimary(&primary);}
 bool renderBlock(const float*pitch,const float*amount,const float*width,float tuning,float mix,const int*triggers,int frames,const OscillatorPhaseInput&phase,const PitchLookup&lookup,float*out,const float*mixByFrame=nullptr,const bool*invalidPitch=nullptr){
 if(!wave_||!pitch||!amount||!width||!triggers||!out||frames<1||frames>256||!std::isfinite(amount[0])||amount[0]<0||amount[0]>1||!std::isfinite(tuning))return false;
 int multiplier=int(amount[0]*3.99f)+1;source_.beginBlock();
 for(int i=0;i<frames;i++){if(triggers[i]==1&&!source_.triggerFrom(phase))return false;float midi=pitch[i]*127.f;midi+=tuning;midi=invalidPitch&&invalidPitch[i]?0.f:std::clamp(midi,0.f,127.f);
 if(!std::isfinite(width[i])||width[i]<0||width[i]>1||!source_.processPWM(*wave_,midi,lookup,out[i],int(width[i]*4096.f),width[i],mixByFrame?mixByFrame[i]:mix,multiplier))return false;}
 return true;
 }
 float fadeWeight()const{return source_.fadeWeight();} bool fading()const{return source_.fading();} float oldPhaseRaw()const{return source_.oldPhaseRaw();}
 bool reset(float phase){return source_.reset(phase);}
 float phaseRaw()const{return source_.phaseRaw();}
};
}



// ---- hard_fm.h ----


// ---- hard_fm_controls.h ----

#include <cmath>
#include <algorithm>
#include <limits>
namespace spirebridge {
// Family5 ratio control:quantized coarse ratios with a double-precision fine region.
inline float hardFMNormalizedRatio(float base,float width){
 if(!std::isfinite(base)||!std::isfinite(width)||width<0||width>1)return std::numeric_limits<float>::quiet_NaN();
 constexpr float semitones[]={-12.f,-7.0195f,0.f,4.9806f,7.0195f,12.f,15.8637f,19.0199f,24.f,27.8631f,31.02f};
 float x=width*10.f;int i=int(x);float f=x-float(i);float ratio=semitones[i]*(1.f/127.f);
 if(f>.3f){double fine=double(f)*0x1.0624de0000000p-8;fine+=-0x1.3a92a40000000p-10;double sum=double(base)+double(ratio);return float(sum+fine);}
 return base+ratio;
}
struct HardFMPitches {float first,second,carrier,gain;};
inline HardFMPitches hardFMPitches(float normalized,float tuning,float width){
 float p=hardFMNormalizedRatio(normalized,width);p*=127.f;p+=tuning;p=std::clamp(p,0.f,127.f);p+=-12.f;p=std::clamp(p,0.f,127.f);
 float second=p+-12.f;second=std::clamp(second,0.f,127.f);float carrier=normalized*127.f;carrier+=tuning;carrier=std::clamp(carrier,0.f,127.f);
 return {p,second,carrier,second+24.f};
}
}



// ---- hard_fm_gain_table.h ----

// ---- shaper_tables.h ----
#include <array>
#include <cmath>
namespace spirebridge {
template<size_t N> inline double evalSeries(const double (&a)[N],double x){
 double b=0,c=0;
 for(size_t k=N-1;k>0;--k){double z=2*x*b-c+a[k]; c=b;b=z;}
 return x*b-c+a[0];
}
template<int N> struct Curve {
 float data[N]{};
 constexpr operator const float*() const {return data;}
};
template<int N,class F> inline Curve<N> makeCurve(F fn) {
 Curve<N> result;
 for(int k=0;k<N;++k) {
  double u=double(k)/(N-1);
  result.data[k]=float(fn(u,2*u-1));
 }
 return result;
}
inline const auto shaperTable0=makeCurve<1024>([](double u,double x){
    const double c[]={0.6392849868,0.4968233125,-0.1441660092,0.004460486356,0.004500462375,-0.001528558326,0.0002885281074,8.960435567e-05,3.742052571e-05,6.105166813e-05,6.021408292e-05,4.147457961e-05,4.131743713e-05};
    double t=2*std::abs(x)-1;
    return std::copysign(evalSeries(c,t),x);
 });
inline const auto shaperTable1=makeCurve<1024>([](double u,double x){
    const double c[]={0.6507117866,0.3943068461,-0.2595041002,0.008041454613,0.00808700628,-0.002741300385,0.0005008434608,0.0001652687888,4.8318951e-05,0.0001104364082,0.0001039099943,7.004563364e-05,7.440741375e-05};
    double t=2*std::abs(x)-1;
    return std::copysign(evalSeries(c,t),x);
 });
inline const auto shaperTable2=makeCurve<1024>([](double u,double x){
    const double c[]={0.6129408125,0.5264056813,-0.1392126268,-0.01440240915,0.02614305974,-0.01978125968,0.01091445791,-0.004312514415,0.001134918758,-5.578405276e-05,0.000284313562,-0.0005469361299,0.0008264379321,-0.000705865579,0.0005633995013,-0.0003121770948,0.0001186971608,-4.171533115e-05,-8.101439814e-05,7.782456764e-06,-9.715849391e-05,-7.671671771e-06,-4.544741212e-05};
    double t=2*std::sqrt(std::abs(x))-1;
    return std::copysign(evalSeries(c,t),x);
 });
inline const auto shaperTable3=makeCurve<1024>([](double u,double x){
    const double c[]={0.4499994978,0.4499980414,-7.95674875e-07,-1.743512838e-06,1.026207193e-07,-1.234814054e-06,-4.605620358e-07,-5.789132316e-07,-9.15004387e-08,-3.593590116e-07,-1.146814969e-07,4.440896895e-07,-2.958345137e-07};
    double t=2*std::abs(x)-1;
    return std::copysign(evalSeries(c,t),x);
 });
inline const auto shaperTable4=makeCurve<1024>([](double u,double x){
    const double c[]={0.2165442016,-0.0491450912,-0.2059268945,0.05739440849,-0.01228935604,0.0002100498193,0.001941505934,-0.001309700459,0.0007330043827,-0.0001832225108,0.0001217352153,3.028888329e-05,3.82955781e-05};
    double t=2*std::abs(x)-1;
    const double b[]={-0.6804043231,-0.4657625518,0.1764695197,-0.03389785763,0.003032962025,0.002157253155,-0.002059161126,0.0009283459495,-0.0004877616314,2.114910863e-05,-8.432587399e-05,-6.674201369e-05,-3.367003425e-05};
    return x<0?evalSeries(b,t):evalSeries(c,t);
 });
inline const auto shaperTable5=makeCurve<32>([](double u,double x){
    if(std::abs(x)<.04)return 0.;
    const double c[]={0.5812701396,0.2181472273,0.244512812,-0.04940819497,0.003639891718,0.008491807665,-0.01023995233,0.008338477458,-0.006025129767,0.003123522476,-0.001857694812};
    return std::copysign(evalSeries(c,(std::abs(x)*31-17)/14),x);
 });
inline const auto shaperTable7 = makeCurve<5>([](double u, double x) {return std::round(1000*std::sin(3.141592653589793*x))*.001;});
inline const auto shaperTable8 = makeCurve<1024>([](double u, double x) {return std::round(1000*std::sin(3.141592653589793*std::copysign((std::abs(x)*1023+1)/1024,x)))*.001;});
inline const auto shaperNegativeTable6=makeCurve<1024>([](double u,double x){
    const double c[]={-0.04634935382,-1.657286094,0.7830203063,-0.3388292593,0.2693249114,0.08251278711,-0.2932814179,0.4477614697,-0.5017406373,0.4829529589,-0.4102960412,0.3135031953,-0.2154073046,0.13243959,-0.07177448757,0.03341834842,-0.0127661868,0.003641173197,-0.0006156183059};
    return u==1?0.:evalSeries(c,2*std::sqrt(std::sqrt(1-u))-1);
 });
inline const auto shaperDriveCurve=makeCurve<32>([](double u,double){
    int i=int(u*31+.5);
    if(i<16){const double c[]={0.058922544037, 0.067731543934, 0.0099574040343, 0.0011982925044, 0.0001246768959, 1.1477363251e-05, -5.4626863147e-05, 8.6829625989e-06};double y=evalSeries(c,(2*i-15.)/15.);return std::round(y*1e4)*1e-4;}
    {const double c[]={0.56362350662, 0.56208642072, 0.20831785961, 0.06906161677, 0.014234482582, -0.0037656577236, -0.0066085717253, -0.0045227443946, -0.0020172886985, -0.00040964936031};double y=evalSeries(c,(2*i-47.)/15.);return std::round(y*1e4)*1e-4;}
 });
inline const auto shaperBitCurve=makeCurve<32>([](double u,double){
    int i=int(u*31+.5);if(i>29)return i==31?65535.:256.;
    if(i<16){const double c[]={2.3461544679, 0.92402638875, -0.023756447734, 0.0082124488923, -0.0031770864728, 0.00064435510536, 7.5765812567e-05, 0.00011914331608};double y=evalSeries(c,(2*i-15.)/15.);return std::exp(y);}
    {const double c[]={4.1527348695, 0.80606223284, 0.030243213365, 0.011107036819, 0.0032083530994, 0.0012084229915, 0.00038088574784, 0.00018568755135, 0.00031713217869, 0.00013944204768};double y=evalSeries(c,(2*i-45.)/13.);return std::exp(y);}
 });
inline const auto shaperRateCurve = makeCurve<32>([](double u,double x){
 if(u==0)return 1.0;
 if(u==1)return 0.0;
 const double a[]={0.30967533, -0.42702272, 0.182481254, -0.0757444716, 0.0092124904, 0.00259972713, -0.00140116035, 0.000184692688, 6.87714634e-05, -3.97146794e-05, -2.30565414e-05};
 double b=0,c=0;
 for(int k=10;k>0;--k){double z=2*x*b-c+a[k]; c=b;b=z;}
 double y=x*b-c+a[0];
 return std::round(1e4*std::clamp(y,0.0,1.0))*.0001;
});
}


namespace spirebridge {
struct FMGain {
 float grid[49][9]{};
 FMGain(){
  struct Knee { double start,slope,bend,tail,roll,ripple,skew,rippleSlope,skewSlope; };
  static constexpr Knee shape[]={
   {6.64939, 0.8785, 1.01512, 0.124231, 0.527146, 0, 0, 0, 0},
   {5.64268, 0.856917, 0.988723, 0.11565, 0.514538, 0, 0, 0, 0},
   {4.02583, 0.332176, 1.87018, 0.209624, 1.39332, 0, 0, 0, 0},
   {5.47361, 0.585457, 0.766583, 0.257239, 0.334179, 0, 0, 0, 0},
   {5.29994, 1.06425, 1.53864, 0.108097, 0.667895, 0, 0, 0, 0},
   {4.39608, 0.907454, 1.35435, 0.10792, 0.695393, 0, 0, 0, 0},
   {5.04666, 0.865901, 0.658993, 0.115806, 0.48513, 0, 0, 0, 0},
   {4.76155, 1.73562, 0.753161, 0.102438, 0.218333, 0, 0, 0, 0},
   {5.20155, 1.00372, 0.961858, 0.111584, 0.59979, 0, 0, 0, 0},
   {5.19727, 1.23092, 1.20385, 0.104952, 0.759392, 0, 0, 0, 0},
   {4.54875, 1.67802, 1.13249, 0.108078, 0.199247, 0, 0, 0, 0},
   {1.60028, 0.0222379, 4.99105, 0.694773, 0.645588, -0.00499314, 0.00112864, -0.00428631, -0.00224924},
   {2.83455, 0.252715, 2.35047, 0.0215512, 0.0212005, -0.00767273, -0.00176271, -0.00371483, -0.0017468},
   {2.99705, 0.3979, 1.55268, 0.259371, 3, -0.00472805, -0.00119084, -0.00229171, -0.00111583},
   {5.55553, 0.981127, 1.49833, 0.112754, 0.587237, 0, 0, 0, 0},
   {4.2081, 0.372113, 1.48958, 0.0925771, 0.605091, 0, 0, 0, 0},
   {3.99438, 5, 0.3, 0.389558, 0.829519, 0.00425361, -0.00257899, 0.00198991, -0.00026934},
   {2.81847, 0.245622, 2.26015, 0.0251364, 0.01, -0.0117621, -0.00175452, -0.0056751, -0.00234153},
   {4.00172, 0.274336, 2.22065, 0.313345, 2.26867, 0, 0, 0, 0},
   {2, 1.83688, 0.335876, 0.529774, 1.00082, 0.00150404, -0.00226058, -0.00227592, -0.00353797},
   {1.96354, 0.602318, 1.52552, 0.0351192, 0.0100001, 0.0118578, -0.00506353, 0.00327383, -0.0023726},
   {1.08951, 4.99995, 0.382587, 0.949966, 0.876235, 0.0171021, 0.00727727, -0.00229286, -0.00407577},
   {4.74098, 0.798322, 1.46352, 0.110455, 0.641061, 0, 0, 0, 0},
   {5.30777, 1.66584, 1.60158, 0.0960332, 1.05483, 0, 0, 0, 0},
   {3.38377, 1.40187, 0.846084, 0.109125, 0.529391, 0, 0, 0, 0},
   {1.99062, 0.146463, 1.9803, 0.245323, 3, 0.00244737, -0.00287843, -0.00310881, -0.00489462},
   {3.8576, 0.194558, 2.20016, 0.665057, 2.80655, 0, 0, 0, 0},
   {0.579944, 0.160499, 2.05482, 0.0254287, 0.0100023, -0.00644635, -0.00379008, 0.00940419, -0.012436},
   {1.82835, 0.28725, 1.76273, 0.0107214, 0.0216339, 0.0133131, -0.00332926, -0.00153958, -0.00710307},
   {3.6927, 0.508133, 1.48364, 0.403174, 2.30443, 0, 0, 0, 0},
   {3.87185, 0.137489, 2.57796, 0.596483, 2.98721, 0, 0, 0, 0},
   {3.92989, 0.0317772, 4.02793, 0.4505, 2.59715, 0, 0, 0, 0},
   {5.69639, 0.937839, 1.41211, 0.112878, 0.57763, 0, 0, 0, 0},
   {3, 0.0835618, 2.41541, 0.529468, 0.339128, 0, 0, 0, 0},
   {5.2861, 0.959551, 1.33306, 0.112052, 0.588031, 0, 0, 0, 0},
   {4.21288, 1.3415, 1.46436, 0.122089, 0.335979, 0, 0, 0, 0},
   {1.84397e-12, 0.593943, 1.35276, 0.00544832, 0.0100007, 0.00331432, -0.00154019, -0.00709884, 0.00048067},
   {0.10125, 0.01, 4.05366, 0.622729, 0.494282, -0.0198807, -0.0100656, 0.00592383, -0.000210125},
   {1.68392e-10, 0.01, 4.289, 0.549297, 0.459525, -0.0271423, -0.0355299, 0.0111222, 0.0066705},
   {2.16127, 0.0586422, 5, 0.303273, 0.460918, 0.00206626, 0.000510561, 0.00100133, 0.000484069},
   {2.97715, 0.541168, 1.33754, 0.0309298, 0.0121788, -0.010218, 0.000378701, -0.00489136, -0.001362},
   {3.10221, 0.105934, 3.03121, 0.148101, 0.0566108, 0, 0, 0, 0},
   {4, 0.275463, 1.69416, 0.15158, 1.092, 0, 0, 0, 0},
   {5.08154, 0.558675, 0.478439, 0.127374, 0.163211, 0, 0, 0, 0},
   {1.97783, 0.0119771, 4.96911, 0.95, 0.914937, 0.0125998, 0.00212421, -0.00573072, -0.0092517},
   {6.53187e-19, 0.149759, 1.86679, 0.499133, 3, -0.00610751, 0.0256262, 0.0104507, -0.0260834},
   {1.41497, 0.0148206, 4.98834, 0.627703, 0.695124, -0.00636734, 0.00455999, 6.49473e-05, 0.00371734},
   {1.03487e-13, 0.0127103, 4.17091, 0.789502, 0.673343, 0.0173899, -0.00281474, -0.00716046, -0.000408514},
   {0.00224775, 5, 0.3, 0.95, 0.718298, 0.002249, 0.00321473, 0.00372078, -0.0097609}
  };
  static constexpr double adjustment[][5]={
   {8.386e-14, 1.6306e-13, 1.378e-13, 1.0171e-13, 6.644e-14},
   {-1.6584e-14, -3.3895e-14, -3.1834e-14, -2.6781e-14, -2.0434e-14},
   {1.1008e-16, 1.626e-16, 5.0363e-17, -3.9552e-17, -6.2702e-17},
   {-3.96e-17, -6.6151e-17, -3.4918e-17, -4.1633e-18, 1.662e-17},
   {-2.9901e-14, -7.2634e-14, -8.9419e-14, -9.4871e-14, -8.7809e-14},
   {-1.1975e-18, -3.4694e-17, -6.7016e-17, -6.245e-17, 1.1181e-17},
   {-4.7162e-17, -7.0006e-17, -1.7191e-17, 3.0531e-17, 5.8622e-17},
   {-3.0639e-15, -5.2308e-15, -2.6788e-15, 1.6515e-16, 2.8837e-15},
   {-6.542e-17, -1.5975e-16, -1.9796e-16, -2.1094e-16, -1.9581e-16},
   {-2.7586e-17, -4.279e-17, -1.5176e-17, 1.0408e-17, 2.6138e-17},
   {1.2917e-18, -1.6383e-17, -3.794e-17, -3.9899e-17, -4.9104e-18},
   {3.1711e-07, -1.3249e-06, 6.0369e-07, -5.5358e-07, 9.2435e-07},
   {1.566e-07, 2.3616e-07, 5.1723e-07, 4.4982e-07, 1.0448e-06},
   {-3.6717e-07, 1.3832e-06, -1.4311e-08, 5.6153e-07, 7.8988e-07},
   {-9.5135e-16, -1.8064e-15, -1.4427e-15, -9.7838e-16, -5.6175e-16},
   {-6.1178e-15, -8.012e-15, -1.1643e-15, 2.9379e-15, 4.5236e-16},
   {5.1535e-06, -9.4197e-06, 3.4711e-06, -1.4971e-06, -1.1879e-06},
   {3.6062e-07, -8.0337e-08, 8.7607e-07, 4.024e-07, 1.4866e-06},
   {2.6541e-18, 1.0495e-17, 6.7318e-18, -1.0148e-17, -5.1956e-17},
   {4.594e-07, -2.5278e-07, 6.3851e-07, 8.4882e-07, -1.0347e-07},
   {-4.3998e-07, 1.8774e-06, -5.5325e-07, 1.4812e-06, -5.9356e-07},
   {-0.00045863, -0.0017955, -0.00062609, -0.00066595, 0.00042726},
   {-2.0597e-15, -1.6865e-15, 1.4773e-15, 2.439e-15, -1.2382e-15},
   {-7.8225e-13, -1.2853e-12, -6.3029e-13, 4.2778e-15, 4.2296e-13},
   {-2.7671e-14, -4.5699e-14, -3.1886e-14, -6.2535e-15, -1.6655e-14},
   {3.3717e-07, 1.2071e-06, 7.4557e-07, 1.0111e-06, 5.5567e-07},
   {-5.376e-16, -8.3969e-16, -4.2548e-16, -2.1077e-17, -7.2995e-17},
   {2.1536e-06, -2.184e-06, 4.2494e-06, -1.4022e-06, 3.1386e-06},
   {1.4527e-07, 5.3475e-07, 3.4296e-07, 8.3528e-07, 1.8017e-07},
   {-8.6985e-16, -2.8738e-15, -4.6146e-15, -8.2425e-16, 7.7605e-16},
   {-4.2858e-14, -6.1384e-14, -2.243e-14, -1.856e-15, -2.0716e-14},
   {-1.8867e-16, -3.1542e-16, -1.7951e-16, -5.5771e-17, 4.3438e-19},
   {1.3762e-12, -4.8958e-13, -6.5369e-12, -1.113e-11, -1.2913e-11},
   {-3.2319e-13, -4.8958e-13, -1.5157e-13, -4.5012e-14, 6.6167e-14},
   {0, 0, 0, 0, 0},
   {-4.2251e-16, -7.2138e-16, -4.4078e-16, -1.7729e-16, -4.6913e-17},
   {0.0010683, 0.0052807, 0.0033748, 0.0035065, -0.0054354},
   {1.7098e-06, 6.4182e-06, 3.4064e-06, 4.0336e-06, -2.1447e-07},
   {1.6533e-05, 8.2275e-05, 2.9082e-05, 4.1485e-05, -2.9738e-05},
   {1.8631e-07, -4.9569e-07, 3.9086e-08, -2.0641e-07, -3.614e-07},
   {-2.0369e-07, 3.6278e-07, 3.1104e-07, -1.3027e-08, 1.3554e-06},
   {-1.3937e-16, -1.5397e-16, 5.5735e-17, 1.1172e-16, 5.3637e-17},
   {1.8116e-13, 1.326e-14, -4.9694e-13, -1.0223e-14, 4.9635e-13},
   {-5.6425e-13, -9.113e-13, -4.1065e-13, 6.7074e-14, 3.751e-13},
   {3.0286e-06, 7.959e-06, 3.9276e-06, 2.3772e-06, -6.3414e-07},
   {4.6367e-05, 9.488e-05, 6.1376e-05, 3.2618e-05, -2.8906e-05},
   {-2.9501e-07, -3.5044e-06, -7.3435e-07, -2.1353e-06, 5.317e-07},
   {-2.6509e-06, -3.7939e-06, -4.3464e-06, -3.8644e-07, 1.9083e-07},
   {2.5015e-05, 6.7401e-05, 6.1724e-05, 5.1121e-05, -8.7297e-05}
  };
  for(int w=0;w<49;w++){
   auto p=shape[w];grid[w][0]=1;
   for(int j=1;j<8;j++){
    double d=std::max(0.,j-p.start),x=(j-4.)/3;
    double m=(1-p.tail)*std::exp(-p.slope*std::pow(d,p.bend))+p.tail*std::exp(-p.roll*d);
    double q=evalSeries(adjustment[w],x);
    double trim=std::sin(3.141592653589793*j/8)*((p.ripple+p.rippleSlope*(j-4))*(j%2?-1:1)+(p.skew+p.skewSlope*(j-4))*std::sin(1.5*j));
    grid[w][j]=float(std::clamp(m+q+trim,0.,1.));
   }
  }
 }
 const float* operator[](int i)const{return grid[i];}
};
inline const FMGain hardFMGain{};
}



// ---- fm_amount_smoother.h ----

#include <cmath>
namespace spirebridge {
// Extra FM CtrlA smoother, distinct from parameter automation and pitch one-pole.
// Owner supplies post-ENV1 attack origin and actual oscillator trigger stream.
class FMAmountSmoother {
 float value_=0,coefficient_=400.f/48000.f;bool active_=false;
 public:
 bool prepare(float rate){if(!std::isfinite(rate)||rate<8000)return false;coefficient_=(1.f/rate)*400.f;return true;}
 void reset(){value_=0;active_=false;}
 float process(float target,int trigger,float envelopeAttackOrigin){
  if(trigger!=0&&envelopeAttackOrigin!=0)active_=true;
  if(active_){float difference=target-value_;value_=coefficient_*difference+value_;if(std::abs(difference)<.0001f)active_=false;}
  else value_=target;
  return value_;
 }
 float value()const{return value_;}bool active()const{return active_;}
};
}



// ---- native_unison.h ----


// ---- native_unison_controls.h ----

namespace spirebridge {
inline const auto unisonSpread=[]{
 std::array<float,17> d{};
 for(int i=0;i<17;i++)d[i]=i?UnisonLayout::detune17[i]*.1f:0;
 return d;
}();
inline const auto unisonDensity=[]{
 std::array<std::array<std::array<float,9>,4>,9> d{};
 for(int n=0;n<9;n++)for(int k=0;k<4;k++)for(int i=0;i<9;i++)
   d[n][k][i]=10*UnisonLayout::density_anchors[n][k][i];
 return d;
}();
}


namespace spirebridge {
// Native scalar/SIMD operation order; tuning includes base + chord BEFORE detune.
// Does not own oscillators or phase policy. No allocations/transcendentals.
struct NativeUnisonLayout {
 struct Voice {float tuning=0,left=0,right=0;};int count=0;std::array<Voice,9>voices{};
 bool configure(int n,float baseTuning,float detune,float density,float width,int chord=0){
  if(n<1||n>9||chord<0||chord>17||!std::isfinite(baseTuning)||!std::isfinite(detune)||!std::isfinite(density)||!std::isfinite(width))return false;
  detune=std::clamp(detune,0.f,1.f);density=std::clamp(density,0.f,1.f);width=std::clamp(width,0.f,1.f);
  float scaled=detune*16.f;int index=int(scaled),next=index<16?index+1:0;float fraction=scaled-float(index);float spread=unisonSpread[next]-unisonSpread[index];spread=spread*fraction;spread=spread+unisonSpread[index];
  for(int j=0;j<n;j++){
   const auto&a=unisonDensity[n-1];float mapped;
   if(density<.5f){float t=density+density;mapped=a[1][j]-a[0][j];mapped=mapped*t;mapped=mapped+a[0][j];}
   else if(density<.75f){float t=density*4.f,left=3.f-t,right=-2.f+t;float b=a[1][j]*left;mapped=a[2][j]*right;mapped=mapped+b;}
   else{float t=density*4.f,left=4.f-t,right=t+-3.f;float b=a[2][j]*left;mapped=a[3][j]*right;mapped=mapped+b;}
   float offset=mapped*spread;float tuning=float(UnisonLayout::chords[n-1][chord][j])+baseTuning;tuning=tuning+offset;
   float w=.5f*width;float pan=w*UnisonLayout::pans[n-1][j];float gain=UnisonLayout::gains[n-1][0];float left=(.5f-pan)*gain,right=(.5f+pan)*gain;
   if(n==3&&j==1){left=left*.7f;right=right*.7f;}else if((n==5&&j==2)||(n==7&&j==3)||(n==9&&j==4)){left=left*.5f;right=right*.5f;}
   voices[j]={tuning,left,right};
  }count=n;return true;
 }
};
}


namespace spirebridge {
// Family5 source group with shared fixed/free/pool starts;NativeWaveWindow bounds apply.
// Native full-component order,2x hold expansion and stereo sum BEFORE box reduction.
class HardFM {
 SelectedWave first_[9],second_[9],carrier_[9];NativeWaveWindow windows_[49];
 const HarmonicWave*wave_=nullptr,*next_=nullptr;float pitchState_=0,sampleRate_=48000;FMAmountSmoother amount_;bool pitchInvalid_=false;
 static float attenuation(float pitch,int wave,float mix){
 float x=pitch*.062992126f;int i=int(x),next=i<8?i+1:0;float f=x-float(i);
 const float*a=hardFMGain[wave],*b=hardFMGain[wave==48?0:wave+1];float current=a[next]-a[i];current*=f;current+=a[i];
 float other=b[next]-b[i];other*=f;float difference=b[i]-current;difference+=other;difference*=mix;difference+=current;return difference;
 }
 public:
 void setAntiClick(bool a){for(int j=0;j<9;j++){first_[j].setAntiClick(a);second_[j].setAntiClick(a);carrier_[j].setAntiClick(a);}}
 HardFM()=default;HardFM(const HardFM&)=delete;HardFM&operator=(const HardFM&)=delete;
 bool reset(float phase,int slot){return slot>=0&&slot<9&&first_[slot].reset(phase)&&second_[slot].reset(phase)&&carrier_[slot].reset(phase);}
 bool prepare(const HarmonicWave&wave,const HarmonicWave&next,const HarmonicWave*previous,const PrimaryWaveBank*primary,bool antiClick,float sampleRate=48000){
 if(wave.wave()<0||wave.wave()>48||(wave.wave()>0&&!previous)||(wave.wave()==0&&(!primary||!primary->ready()))||next.wave()!=(wave.wave()==48?0:wave.wave()+1)||!windows_[wave.wave()].bind(wave,previous,wave.wave()==48?nullptr:&next,primary)||!amount_.prepare(sampleRate))return false;
 wave_=&wave;next_=&next;sampleRate_=sampleRate;pitchState_=0;pitchInvalid_=false;amount_.reset();
 for(int j=0;j<9;j++){if(!first_[j].prepare(wave,0,antiClick,sampleRate)||!second_[j].prepare(next,0,antiClick,sampleRate)||!carrier_[j].prepare(wave,0,antiClick,sampleRate)||!carrier_[j].bindWindow(&windows_[wave.wave()])||!carrier_[j].bindPitchScale(.5f))return false;}
 return true;
 }
 bool selectWave(const HarmonicWave&wave,const HarmonicWave&next,const HarmonicWave*previous,const PrimaryWaveBank*primary){
 if(!wave_||wave.wave()<0||wave.wave()>48||(wave.wave()>0&&!previous)||(wave.wave()==0&&(!primary||!primary->ready()))||next.wave()!=(wave.wave()==48?0:wave.wave()+1))return false;
 auto&window=windows_[wave.wave()];if(!window.bind(wave,previous,wave.wave()==48?nullptr:&next,primary))return false;wave_=&wave;next_=&next;for(int j=0;j<9;j++){first_[j].primeColdWave(wave);second_[j].primeColdWave(next);carrier_[j].setDesiredWindow(&window);carrier_[j].primeColdWave(wave);}return true;
 }
 bool renderBlock(const float*pitch,const float*amount,const float*width,float mix,const int*triggers,int frames,const NativeUnisonLayout&layout,OscillatorPhaseInput phase,const PitchLookup&lookup,float attackOrigin,float*outL,float*outR,const float*mixByFrame=nullptr,const bool*invalidPitch=nullptr){
 if(!wave_||!pitch||!amount||!width||!triggers||!outL||!outR||frames<1||frames>256||layout.count<1||layout.count>9||!std::isfinite(mix)||mix<0||mix>1||lookup.sampleRate()!=sampleRate_)return false;
 bool constantBlend=true;const float initialBlend=mixByFrame?mixByFrame[0]:mix;
 if(mixByFrame)for(int i=0;i<frames;i++){float value=mixByFrame[i];if(!std::isfinite(value)||value<0||value>1)return false;if(value!=initialBlend)constantBlend=false;}
 // Native357090/357ad0 mode1 keeps running without a phase draw.
 if(phase.mode==PhaseStartMode::Coherent)phase.mode=PhaseStartMode::FreeRun;
 int n=frames*2;float normalized[512],p1[512],p2[512],pc[512],gain[512],m1[512],m2[512],values[512],left[512]{},right[512]{};int event[512]{};bool exceptional[512];
 for(int i=0;i<n;i++){int k=i/2;if(!std::isfinite(pitch[k])||!std::isfinite(amount[k])||amount[k]<0||amount[k]>1||!std::isfinite(width[k])||width[k]<0||width[k]>1)return false;if(invalidPitch&&invalidPitch[k])pitchInvalid_=true;exceptional[i]=pitchInvalid_;if(!pitchInvalid_){float difference=pitch[k]-pitchState_;difference*=.05f;pitchState_+=difference;}normalized[i]=pitchInvalid_?0.f:pitchState_;if(!(i&1))event[i]=triggers[k];}
 bool hasPhaseTrigger=false;for(int i=0;i<n;i++)hasPhaseTrigger|=event[i]==1;
 bool constantPitchWidth=true;for(int i=1;i<n;i++)if(exceptional[i]!=exceptional[0]||normalized[i]!=normalized[0]||width[i/2]!=width[0]){constantPitchWidth=false;break;}
 phase.count=layout.count;
 for(int j=0;j<layout.count;j++){
 phase.slot=j;const auto&u=layout.voices[j];if(constantPitchWidth){const auto p=exceptional[0]?HardFMPitches{0,0,0,24}:hardFMPitches(normalized[0],u.tuning,width[0]);for(int i=0;i<n;i++){p1[i]=p.first;p2[i]=p.second;pc[i]=p.carrier;gain[i]=p.gain;}}else for(int i=0;i<n;i++){auto p=exceptional[i]?HardFMPitches{0,0,0,24}:hardFMPitches(normalized[i],u.tuning,width[i/2]);p1[i]=p.first;p2[i]=p.second;pc[i]=p.carrier;gain[i]=p.gain;}
 first_[j].beginBlock();bool firstFast=false;second_[j].beginBlock();bool pairDone=false;
  if(!hasPhaseTrigger&&first_[j].steadyRawReady(*wave_,p1,lookup,n)&&second_[j].steadyRawReady(*next_,p2,lookup,n)){SelectedWave::steadyRawPair(first_[j],m1,second_[j],m2,n);firstFast=pairDone=true;}
  if(!pairDone&&!hasPhaseTrigger&&!first_[j].trySteadyBlock(*wave_,p1,nullptr,lookup,m1,n,firstFast))return false;if(!firstFast){const bool v=first_[j].blockReady(*wave_,lookup)&&SelectedWave::validPitches(p1,n);for(int i=0;i<n;i++){if(event[i]==1&&!first_[j].triggerFrom(phase))return false;if(!(v?first_[j].processValidated(*wave_,p1[i],lookup,m1[i],0,0,1):first_[j].process(*wave_,p1[i],0,lookup,m1[i])))return false;}}
 bool secondFast=pairDone;if(!pairDone&&!hasPhaseTrigger&&!second_[j].trySteadyBlock(*next_,p2,nullptr,lookup,m2,n,secondFast))return false;if(!secondFast){const bool v=second_[j].blockReady(*next_,lookup)&&SelectedWave::validPitches(p2,n);for(int i=0;i<n;i++){if(event[i]==1&&!second_[j].triggerFrom(phase))return false;if(!(v?second_[j].processValidated(*next_,p2[i],lookup,m2[i],0,0,1):second_[j].process(*next_,p2[i],0,lookup,m2[i])))return false;}}
 const bool constantGain=constantPitchWidth&&constantBlend;const float fixedGain=constantGain?attenuation(gain[0],wave_->wave(),initialBlend):0;
 for(int i=0;i<n;i++){float blend=mixByFrame?mixByFrame[i/2]:mix;m1[i]*=1.f-blend;float second=m2[i]*blend;m1[i]+=second;float a=amount_.process(amount[i/2],event[i],attackOrigin);float scale=wave_->wave()==0?a:(blend+1.f)*a;scale*=constantGain?fixedGain:attenuation(gain[i],wave_->wave(),blend);m1[i]*=scale;m1[i]*=4096.f;}
 carrier_[j].beginBlock();bool carrierFast=false;if(!hasPhaseTrigger&&!carrier_[j].trySteadyBlock(*wave_,pc,m1,lookup,values,n,carrierFast))return false;bool cv=!carrierFast&&carrier_[j].blockReady(*wave_,lookup)&&SelectedWave::validPitches(pc,n);for(int i=0;i<n&&cv;i++)cv=std::isfinite(m1[i]);for(int i=0;i<n;i++){if(!carrierFast){if(event[i]==1&&!carrier_[j].triggerFrom(phase))return false;if(!(cv?carrier_[j].processValidatedModulated(*wave_,pc[i],m1[i],lookup,values[i]):carrier_[j].process(*wave_,pc[i],m1[i],lookup,values[i])))return false;}float l=values[i]*u.left,r=values[i]*u.right;left[i]+=l;right[i]+=r;}
 }
 for(int i=0;i<frames;i++){float l=0,r=0;l+=left[2*i];l+=left[2*i+1];r+=right[2*i];r+=right[2*i+1];outL[i]=l*.5f;outR[i]=r*.5f;}
 return true;
 }
 bool pitchInvalid()const{return pitchInvalid_;}
 float pitchState()const{return pitchState_;}
 float phaseRaw(int role,int slot=0)const{return role==0?first_[slot].phaseRaw():role==1?second_[slot].phaseRaw():carrier_[slot].phaseRaw();}
};
}



// ---- vowel.h ----



// ---- vowel_filter.h ----

#include <algorithm>
#include <cmath>
namespace spirebridge {
// Family6 four parallel feedback allpass resonators. Coefficients use callback-first
// CtrlA/B;band0 feedback follows CtrlB perframe. This distinction is native behavior.
class VowelFilter {
 public:
 struct State {float z[4][2][2]{},feedback[4][2]{},g[4]{};};
 private:
 State state_;float inverseRate_=1.f/48000.f;
 static float allpass(float x,float g,float&z){float product=g*x;float y=z-product;float next=g*y;next+=x;z=next;return y;}
 public:
 bool prepare(float rate){if(!std::isfinite(rate)||rate<8000||rate>192000)return false;inverseRate_=1.f/rate;state_={};return true;}
 const State&state()const{return state_;}
 bool renderBlock(const float*inL,const float*inR,const float*amount,const float*width,int frames,float*outL,float*outR){
 if(!inL||!inR||!amount||!width||!outL||!outR||frames<1||frames>256)return false;
 for(int i=0;i<frames;i++){if(!std::isfinite(amount[i])||amount[i]<0||amount[i]>1||!std::isfinite(width[i])||width[i]<0||width[i]>1||!std::isfinite(inL[i])||!std::isfinite(inR[i]))return false;}
 constexpr float formants[4][5]={{805,660,305,480,325},{1140,1670,2300,890,600},{2900,2660,3000,2400,2400},{3900,3600,3650,3300,3400}};
 float position=std::clamp(amount[0],0.f,1.f)*4.f;int index=int(position),next=std::min(index+1,4);float fraction=position-float(index);
 for(int band=0;band<4;band++){
 float f=formants[band][next]-formants[band][index];f*=fraction;f+=formants[band][index];float scale=width[0]*2.4f;scale+=1.1f;f*=scale;f+=-100.f;float shift=width[0]*600.f;f+=shift;f*=inverseRate_;float numerator=1.f-f,denominator=f+1.f;float g=numerator/denominator;state_.g[band]=g;
 }
 for(int i=0;i<frames;i++){
 const float inputL=inL[i],inputR=inR[i];float sumL=0,sumR=0;
 for(int band=0;band<4;band++){float g=state_.g[band];float r=-.976f;if(band==0&&width[i]<.2f){r=width[i]*-.38f;r+=-.9f;}
 float l=state_.feedback[band][0]*r;l+=inputL;float right=state_.feedback[band][1]*r;right+=inputR;
 for(int pass=0;pass<2;pass++){l=allpass(l,g,state_.z[band][0][0]);l=allpass(l,g,state_.z[band][0][1]);right=allpass(right,g,state_.z[band][1][0]);right=allpass(right,g,state_.z[band][1][1]);}
 state_.feedback[band][0]=l;state_.feedback[band][1]=right;sumL+=l;sumR+=right;
 }
 outL[i]=sumL*.25f;outR[i]=sumR*.25f;if(!std::isfinite(outL[i])||!std::isfinite(outR[i]))return false;
 }
 return true;
 }
};
}


namespace spirebridge {
// Family6: unshifted primary/selected readers, then one shared stereo formant bank.
// Prepared immutable waves are owned by the engine and must outlive this group.
class Vowel {
 SelectedWave sources_[9];const HarmonicWave*wave_=nullptr;VowelFilter filter_;
 public:
 void setAntiClick(bool a){for(auto&r:sources_)r.setAntiClick(a);}
 bool selectWave(const HarmonicWave&wave){if(!wave_||wave.wave()<0)return false;wave_=&wave;for(auto&s:sources_)s.primeColdWave(wave);return true;}
 bool prepare(const HarmonicWave&wave,const PrimaryWaveBank&primary,bool antiClick,float sampleRate=48000){
 wave_=&wave;if(!filter_.prepare(sampleRate))return false;
 for(auto&s:sources_)if(!s.prepare(wave,0,antiClick,sampleRate)||!s.bindPrimary(&primary))return false;return true;
 }
 bool reset(float phase,int slot){return slot>=0&&slot<9&&sources_[slot].reset(phase);}
 bool renderBlock(const float*pitch,const float*amount,const float*width,float mix,const int*triggers,int frames,const NativeUnisonLayout&layout,OscillatorPhaseInput phase,const PitchLookup&lookup,float*outL,float*outR,const float*mixByFrame=nullptr,const bool*invalidPitch=nullptr){
 if(!wave_||!pitch||!amount||!width||!triggers||!outL||!outR||frames<1||frames>256||phase.count<1||phase.count>9)return false;
 for(int i=0;i<frames;i++)outL[i]=outR[i]=0;
 for(int j=0;j<phase.count;j++){
 phase.slot=j;auto&s=sources_[j];s.beginBlock();const auto&u=layout.voices[j];
 for(int i=0;i<frames;i++){
 if(triggers[i]==1&&!s.triggerFrom(phase))return false;
 float midi=pitch[i]*127.f;midi+=u.tuning;midi=invalidPitch&&invalidPitch[i]?0.f:std::clamp(midi,0.f,127.f);float value;
 if(!s.process(*wave_,midi,0,lookup,value,0,0,mixByFrame?mixByFrame[i]:mix))return false;
 float l=value*u.left,r=value*u.right;outL[i]+=l;outR[i]+=r;
 }
 }
 return filter_.renderBlock(outL,outR,amount,width,frames,outL,outR);
 }
};
}



// ---- noise_wt.h ----



// ---- noise_generator.h ----

#include <cstdint>
#include <cmath>
namespace spirebridge {
// Noise-family stereo pink source from common OSC351670..352314, before its
// filter and WT crossmix. Trigger takes the already mapped/modulated phase base.
class NoiseGenerator {
 struct Stream {uint32_t a=0x67452301u,b=0xefcdab89u;float p0=0,p1=0,p2=0;
  float sample(){float w=float(int32_t(b))*6.98491959e-11f;float x=w*.099046f;float old=p0*.99765003f;p0=x+old;x=w*.29651639f;old=p1*.963f;p1=x+old;x=w*1.0526913f;old=p2*.57f;p2=x+old;a=a^b;b=b+a;float feed=w*.1848f;feed=feed+p0;float out=p2+p1;return out+feed;}
 } left_,right_;
 public:
 NoiseGenerator(){right_.b=0xefabcd89u;}
 void reset(){left_=Stream{};right_=Stream{};right_.b=0xefabcd89u;}
 bool trigger(float phaseBase){if(!std::isfinite(phaseBase)||phaseBase<0||phaseBase>1)return false;if(phaseBase==0)return true;
  left_=Stream{};right_=Stream{};left_.b=0xefcd0000u+uint32_t(int(phaseBase*43913.f));right_.b=0xefab0000u+uint32_t(int(phaseBase*52617.f));return true;
 }
 void process(float&l,float&r,float width){float a=left_.sample(),b=right_.sample();float half=width*.5f,same=.5f+half,other=.5f-half;l=b*other+a*same;r=a*other+b*same;}
};
}



// ---- noise_filter.h ----

// ---- noise_controls.h ----

namespace spirebridge {
inline const auto noisePitchHz=makeCurve<128>([](double u,double x){return 440*std::exp2((127*u-69)/12);});
}



// ---- chorus_tables.h ----

namespace spirebridge {
inline const auto chorusVoiceDelay=[] {
 std::array<float,16> a{};
 // Independently positioned taps in milliseconds for each voice layout.
 for(int n=1;n<=4;n++)for(int j=0;j<n;j++){
  int ms=n==1?40:n==2?32+9*j:n==3?25+8*j+j*j:12+11*j+(j==2?3:j==3?-3:0);
  a[4*(n-1)+j]=float(ms*.001);
 }
 return a;
}();
inline const auto chorusVoicePhase=[] {
 std::array<float,16> a{};
 for(int n=1;n<=4;n++)for(int j=0;j<n;j++)a[4*(n-1)+j]=1-.25f*(n-1-j);
 return a;
}();
inline constexpr float chorusRate[]={0,.06f,.17f,.33f,.83f,1.25f,2,2.9f,5,10,30,100};
// Delay periods in seconds times BPM, including triplets and dotted values.
inline constexpr float delayStep[]={60.f/16,60.f/8,60.f/6,90.f/8,60.f/4,60.f/3,90.f/4,60.f/2,120.f/3,90.f/2,60,240.f/3,90,120,480.f/3,180,240,480,960,1920,3840};
inline const auto chorusFeedbackScale = makeCurve<4>([](double u, double x) {return 1-.30*u;});
inline const auto chorusDelayCurve = makeCurve<32>([](double u,double x){
 if(u==0)return 0.0;
 if(u==1)return 1.0;
 const double a[]={0.379831553, 0.509195427, 0.128765817, -0.00923834782, -0.00956843674, -7.14639357e-05, 0.00110222949, 0.000147945938, -0.000147382397, -3.20018847e-05, 1.67907038e-05};
 double b=0,c=0;
 for(int k=10;k>0;--k){double z=2*x*b-c+a[k]; c=b;b=z;}
 double y=x*b-c+a[0];
 return std::clamp(y,0.0,1.0);
});
inline const auto chorusCurveA = makeCurve<32>([](double u,double x){
 if(u==0)return 0.0;
 if(u==1)return 1.0;
 const double a[]={0.272396633, 0.406902796, 0.191568986, 0.078795396, 0.0301956337, 0.0119160061, 0.00482066715, 0.00199769766, 0.000841240109, 0.000352779992, 0.000151531192};
 double b=0,c=0;
 for(int k=10;k>0;--k){double z=2*x*b-c+a[k]; c=b;b=z;}
 double y=x*b-c+a[0];
 return std::clamp(y,0.0,1.0);
});
inline const auto chorusCurveB = makeCurve<32>([](double u,double x){
 if(u==0)return 0.0;
 if(u==1)return 1.0;
 const double a[]={0.358445411, 0.461764435, 0.12883581, 0.0334039932, 0.0107929348, 0.0039991725, 0.00156203513, 0.00066065315, 0.000285062018, 0.000145497695, 6.56601319e-05};
 double b=0,c=0;
 for(int k=10;k>0;--k){double z=2*x*b-c+a[k]; c=b;b=z;}
 double y=x*b-c+a[0];
 return std::clamp(y,0.0,1.0);
});
inline const auto chorusShape = makeCurve<256>([](double u, double x) {return std::round(500*(1-std::cos(6.283185307179586*255*u/256)))*.001;});
inline const auto fxSemitoneHz = makeCurve<120>([](double u, double x) {return 440*std::exp2((119*u-53)/12);});
inline const auto fxOnePoleCoef = makeCurve<1024>([](double u, double x) {return std::round(1000*std::sin(3.141592653589793*1023*u/1024))*.001;});
inline const auto reverbDampCurve = makeCurve<32>([](double u,double x){
 if(u==0)return 0.0;
 if(u==1)return 1.0;
 const double a[]={0.318542196, 0.439981393, 0.159225617, 0.0503312928, 0.0179178142, 0.00772027369, 0.00341193513, 0.00161047301, 0.000754994792, 0.000344491748, 0.000140728519};
 double b=0,c=0;
 for(int k=10;k>0;--k){double z=2*x*b-c+a[k]; c=b;b=z;}
 double y=x*b-c+a[0];
 return std::clamp(y,0.0,1.0);
});
}


#include <algorithm>
#include <cmath>
namespace spirebridge {
// Isolated Noise-family SVF helper0x356340, not a complete Noise oscillator.
// Four held-input substeps. Native coefficient half-selection uses the first lane
// of each four-control group; preserve block partition when modulation crosses .5.
class NoiseFilter {
 struct State {float low=0,band=0,high=0,notch=0;} state_[2];float sr_=48000;bool valid_=false,coefficientValid_=false;float cachedP_=0,cachedCoefficient_=0;
 static float lookup(const float*t,int last,float pos){int i=int(pos),j=i>=last?0:i+1;float f=pos-std::floor(pos);return t[i]+(t[j]-t[i])*f;}
 static float channel(float x,State&s,float coefficient,float damping,bool highpass){float out=0;for(int step=0;step<4;step++){s.notch=x-damping*s.band;s.low=coefficient*s.band+s.low;s.high=s.notch-s.low;s.band=coefficient*s.high+s.band;float y=(highpass?s.high:s.low)*.25f;out=step?y+out:y;}return out;}
 public:
 bool configure(float sr=48000){valid_=false;coefficientValid_=false;if(!std::isfinite(sr)||sr<32000||sr>192000)return false;sr_=sr;valid_=true;return true;}
 void reset(){for(auto&s:state_)s=State{};}
 bool process(float*l,float*r,const float*cut,const float*res,const float*extra,int n,bool keyFollow=false,bool highpass=false,float note=57,const int*trigger=nullptr,const bool*invalidPitch=nullptr){
  if(!valid_||!l||!r||!cut||!res||!extra||n<1||n>256||!std::isfinite(note))return false;
  float offset=note*.0078740157f;offset=offset+-.094488189f;
  for(int i=0;i<n;i++){
   if(trigger&&trigger[i]==1)reset();float p;
   if(keyFollow){p=cut[i]+offset;p=invalidPitch&&invalidPitch[i]?0.f:std::clamp(p,0.f,1.f);}else{p=cut[i]+cut[i];if(cut[i&~3]>.5f)p=p+-1.f;p=std::clamp(p,0.f,.9f);}
   // Exact reuse for unchanged decoded cutoff; modulation recomputes normally.
   float coefficient;if(coefficientValid_&&p==cachedP_)coefficient=cachedCoefficient_;
   else{float hz=lookup(noisePitchHz,127,p*127.f);float normalized=hz*(1.f/sr_);normalized=std::clamp(normalized,0.f,1.f);coefficient=lookup(fxOnePoleCoef,1023,normalized*1023.f);cachedP_=p;cachedCoefficient_=coefficient;coefficientValid_=true;}
   float damping=extra[i]*.89f;damping=damping+-.89f;damping=damping*res[i];damping=damping+.9f;
   bool hp=keyFollow?highpass:cut[i]>.5f;l[i]=channel(l[i],state_[0],coefficient,damping,hp);r[i]=channel(r[i],state_[1],coefficient,damping,hp);
  }return true;
 }
};
}


namespace spirebridge {
// Family1 selected-wave branch. CtrlB shifts the wave and controls the Noise SVF.
// Source phase ownership is separate from the stereo noise generator's seed.
class NoiseWT {
 SelectedWave readers_[9];const HarmonicWave*wave_=nullptr;NoiseGenerator noise_;NoiseFilter filter_;
 public:
 void setAntiClick(bool a){for(auto&r:readers_)r.setAntiClick(a);}
 bool selectWave(const HarmonicWave&wave){if(!wave_||wave.wave()<0)return false;wave_=&wave;for(auto&r:readers_)r.primeColdWave(wave);return true;}
 bool prepare(const HarmonicWave&wave,bool antiClick,float sampleRate=48000){wave_=&wave;noise_.reset();if(!filter_.configure(sampleRate))return false;filter_.reset();for(auto&r:readers_)if(!r.prepare(wave,0,antiClick,sampleRate))return false;return true;}
 bool reset(float phase,int slot){return slot>=0&&slot<9&&readers_[slot].reset(phase);}
 bool renderBlock(const float*pitch,const float*amount,const float*width,float mix,const int*trigger,int frames,const NativeUnisonLayout&layout,OscillatorPhaseInput phase,const PitchLookup&lookup,float stereoWidth,bool keyFollow,bool highpass,float*outL,float*outR,const float*mixByFrame=nullptr,const bool*invalidPitch=nullptr){
 if(!amount||!renderSource(pitch,width,mix,trigger,frames,layout,phase,lookup,stereoWidth,outL,outR,mixByFrame,invalidPitch))return false;
 float extra[256];int filterTrigger[256];for(int i=0;i<frames;i++){extra[i]=mixByFrame?mixByFrame[i]:mix;filterTrigger[i]=trigger[i]==1&&phase.base>0?1:0;}
 return filter_.process(outL,outR,keyFollow?pitch:amount,width,extra,frames,keyFollow,highpass,layout.voices[0].tuning,filterTrigger,invalidPitch);
 }
 bool renderSource(const float*pitch,const float*width,float mix,const int*trigger,int frames,const NativeUnisonLayout&layout,OscillatorPhaseInput phase,const PitchLookup&lookup,float stereoWidth,float*outL,float*outR,const float*mixByFrame=nullptr,const bool*invalidPitch=nullptr){
 if(!wave_||!pitch||!width||!trigger||!outL||!outR||frames<1||frames>256||phase.count<1||phase.count>9||layout.count!=phase.count||!std::isfinite(stereoWidth)||stereoWidth<0||stereoWidth>1||!std::isfinite(mix)||mix<0||mix>1)return false;
 for(int i=0;i<frames;i++){if(mixByFrame&&(!std::isfinite(mixByFrame[i])||mixByFrame[i]<0||mixByFrame[i]>1))return false;outL[i]=outR[i]=0;}
 for(int j=0;j<phase.count;j++){auto&r=readers_[j];r.beginBlock();phase.slot=j;const auto&u=layout.voices[j];for(int i=0;i<frames;i++){
 if(trigger[i]==1&&!r.triggerFrom(phase))return false;float midi=pitch[i]*127.f;midi+=u.tuning;midi=invalidPitch&&invalidPitch[i]?0.f:std::clamp(midi,0.f,127.f);float value;
 if(!std::isfinite(width[i])||width[i]<0||width[i]>1||!r.process(*wave_,midi,0,lookup,value,int(width[i]*4096.f)))return false;
 float l=value*u.left,right=value*u.right;outL[i]+=l;outR[i]+=right;
 }}
 for(int i=0;i<frames;i++){if(trigger[i]==1&&!noise_.trigger(phase.base))return false;float l,r;noise_.process(l,r,stereoWidth);float blend=mixByFrame?mixByFrame[i]:mix;float complement=1.f-blend;l*=complement;r*=complement;float selectedL=blend*outL[i],selectedR=blend*outR[i];outL[i]=l+selectedL;outR[i]=r+selectedR;}
 return true;
 }
};
}




// ---- noise_oscillator.h ----


namespace spirebridge {
// Noise family with WTmix fixed to zero. No WT/unison/voice lifecycle binding.
// Inputs are decoded controls, NOT raw public parameters: key-follow selects the
// normalized pitch stream instead of CtrlA, tuningSemitones is voice+b0, and
// phaseBase is mapped/modulated Phase. Caller owns actual voice trigger timing.
class NoiseOscillator {
 NoiseGenerator source_;NoiseFilter filter_;bool valid_=false;
 public:
 bool configure(float sr){valid_=filter_.configure(sr);return valid_;}
 void reset(){source_.reset();filter_.reset();}
 bool process(float*l,float*r,int n,float phaseBase,float width,const float*ctrlA,
              const float*ctrlB,const float*pitch,float tuningSemitones,
              bool keyFollow,bool highpass,const int*trigger,const bool*invalidPitch=nullptr){
  if(!valid_||!l||!r||!ctrlA||!ctrlB||(keyFollow&&!pitch)||n<1||n>256||
     !std::isfinite(phaseBase)||phaseBase<0||phaseBase>1||
     !std::isfinite(width)||width<0||width>1||!std::isfinite(tuningSemitones))return false;
  float extra[256]{};int filterTrigger[256]{};
  for(int i=0;i<n;i++){
   if(trigger&&trigger[i]==1){source_.trigger(phaseBase);if(phaseBase>0)filterTrigger[i]=1;}
   source_.process(l[i],r[i],width);
  }
  return filter_.process(l,r,keyFollow?pitch:ctrlA,ctrlB,extra,n,keyFollow,highpass,tuningSemitones,filterTrigger,invalidPitch);
 }
};
}



// ---- fixed_sine_fm.h ----

// ---- fading_phase_modulated_sine.h ----

// ---- phase_modulated_sine.h ----

// ---- sine_cycle.h ----

#include <array>
#include <cmath>
#include <memory>

namespace spirebridge {
// Mathematically generated Wave0 bank0 with recovered spectral corrections and decimal grid.
// The temporary eight-bank model exists only during off-RT preparation; runtime retains32KiB.
// Prepare by constructing off RT. The owner supplies a finite phase in(-1,4096] (native FM permits a negative fraction at index0).
// Native inlined FM/AM Sin uses this fixed bank, independently of pitch/mip selection.
class SineCycle {
 struct Point {float value,slope;};using Table=std::array<Point,4096>;
 static const Table&table(){static const Table data=[](){Table t{};auto model=std::make_unique<HarmonicWave>();model->prepare(0);
  for(int i=0;i<4096;i++){
   double value=std::round(double(model->samplePoint(i,0,0))*1000000.);
   double next=std::round(double(model->samplePoint((i+1)&4095,0,0))*1000000.);
   t[i]={float(value/1000000.),float((next-value)/1000000.)};
  }return t;}();return data;}
 const Table&points_;
 public:
 SineCycle():points_(table()){}
 // Shift integer lookup index without rounding away the original phase fraction.
 float sampleRaw(float phase,int indexShift=0)const{int raw=int(phase),index=((raw&4095)+(indexShift&4095))&4095;float fraction=phase-float(raw);float delta=points_[index].slope*fraction;return points_[index].value+delta;}
};
}


namespace spirebridge {
// Isolated no-fade FM carrier arithmetic. Step/modulation use4096 cycle units.
// Owner supplies pitch increments and trigger policy; this is NOT full Spire FM.
class PhaseModulatedSine {
 SineCycle cycle_;float phase_=0;
 public:
 bool reset(float phase=0){if(!std::isfinite(phase)||phase<0||phase>=4096)return false;phase_=phase;return true;}
 float phaseRaw()const{return phase_;}
 const float*phaseAddress()const{return &phase_;}
 bool process(float step,float modulation,float&out,int indexShift=0){
  if(!std::isfinite(step)||step<0||step>=2048||!std::isfinite(modulation))return false;
  float lookup=modulation+phase_;if(lookup>4096)lookup=lookup+-4096.f;
  if(lookup<0)lookup=lookup+4095.f; // native357ad0 asymmetric wrap, NOT modulo4096
  if(lookup<=-1||lookup>4096)return false; // extreme native negative-index corner not modelled
  out=cycle_.sampleRaw(lookup,indexShift);float next=step+phase_;if(next>=4096)next=next+-4096.f;phase_=next;return true;
 }
};
}



namespace spirebridge {
// Fixed-wave Sin carrier retrigger crossfade. Owner supplies fresh-voice flag,
// last cached pitch step and fade rate. General wave changes / phase pools remain separate.
class FadingPhaseModulatedSine {
 PhaseModulatedSine current_,old_;float oldStep_=0,weight_=0,rate_=0;bool active_=false,firstWave_=false,pendingWave_=false,waveFade_=false;float lastStep_=0;
 void applyPendingWave(){if(pendingWave_){if(!active_&&waveFade_){old_.reset(current_.phaseRaw());oldStep_=lastStep_;weight_=1;active_=true;}pendingWave_=false;}}
 public:
 bool prepare(float sampleRate){if(!std::isfinite(sampleRate)||sampleRate<8000)return false;rate_=220.5f/sampleRate;return true;}
 bool reset(float phase=0){if(!current_.reset(phase))return false;active_=false;weight_=0;return true;}
 bool trigger(float phase,float cachedStep,bool allowFade,bool fresh,bool resetPhase=true){
  applyPendingWave();if(active_)return true; // native ignores retriggers while fade is active
  if(!resetPhase)phase=current_.phaseRaw();
  if(!std::isfinite(phase)||phase<0||phase>=4096||!std::isfinite(cachedStep)||cachedStep<0||cachedStep>=2048)return false;
  if(allowFade){old_.reset(current_.phaseRaw());oldStep_=cachedStep;weight_=1;active_=!fresh;}
  return current_.reset(phase);
 }
 bool triggerFrom(const OscillatorPhaseInput&input,float cachedStep){applyPendingWave();if(active_)return true;float raw;if(!input.next(current_.phaseRaw(),raw))return false;if(!trigger(raw,cachedStep,input.antiClick,input.fresh))return false;input.remember(current_.phaseAddress());return true;}
 // Native selected-wave cache is initially unset. Its first wrap starts a
 // same-wave fade on the next sample, independent of the fresh-attack flag.
 void setWaveFade(bool allowFade){waveFade_=allowFade;} // live Anticlick
 void initialWaveTransition(bool allowFade){firstWave_=true;pendingWave_=false;waveFade_=allowFade;lastStep_=0;}
 void beginBlock(){pendingWave_=false;} // native pending flag is callback-local
 bool syncResetCurrent(){applyPendingWave();return current_.reset(0);}
 float phaseRaw()const{return current_.phaseRaw();}float oldPhaseRaw()const{return old_.phaseRaw();}
 float fadeWeight()const{return weight_;}bool fading()const{return active_;}
 bool process(float step,float modulation,float&out,int indexShift=0){
  applyPendingWave();
  float before=current_.phaseRaw();if(!current_.process(step,modulation,out,indexShift))return false;lastStep_=step;
  if(firstWave_&&current_.phaseRaw()<before){firstWave_=false;pendingWave_=true;}
  if(active_){float previous;if(!old_.process(oldStep_,modulation,previous,indexShift))return false;
   out=previous*weight_+out*(1.f-weight_);weight_=weight_-rate_;if(weight_<=0)active_=false;
  }return true;
 }
};
}




#include <algorithm>
namespace spirebridge {
// FM source with owner-supplied retrigger and reset/free-phase policy.
// Wave0 uses analytic Sin; bindWave selects an immutable harmonic model.
// CtrlA must already include the owner's trigger-dependent control smoothing.
// Poly phase pools, unison and whole-preset compatibility remain separate.
class FixedSineFM {
 SelectedWave waveCarrier_,waveParallel_;const HarmonicWave*wave_=nullptr;float sampleRate_=48000;
 FadingPhaseModulatedSine carrier_,modulator_,parallel_;float pitchState_=0,modStep_=0,parallelStep_=0,carrierStep_=0;int modIndex_=0,parallelIndex_=0,carrierIndex_=0;bool pitchInvalid_=false;
 public:
 void setAntiClick(bool a){waveCarrier_.setAntiClick(a);waveParallel_.setAntiClick(a);carrier_.setWaveFade(a);parallel_.setWaveFade(a);}
 bool selectWave(const HarmonicWave&wave){if(!wave_||wave.wave()<0)return false;wave_=&wave;waveCarrier_.primeColdWave(wave);waveParallel_.primeColdWave(wave);return true;}
 // Cold preparation only, before processing; arms initial selected-wave cache transition.
 bool prepare(float rate,bool antiClick=false){if(!carrier_.prepare(rate)||!modulator_.prepare(rate)||!parallel_.prepare(rate))return false;carrier_.initialWaveTransition(antiClick);parallel_.initialWaveTransition(antiClick);sampleRate_=rate;return true;}
 bool bindWave(const HarmonicWave*wave,bool antiClick){wave_=wave;return !wave_||(waveCarrier_.prepare(*wave_,0,antiClick,sampleRate_)&&waveParallel_.prepare(*wave_,0,antiClick,sampleRate_));}
 void beginBlock(){waveCarrier_.beginBlock();waveParallel_.beginBlock();carrier_.beginBlock();parallel_.beginBlock();}
 bool reset(float raw){return (!wave_||(waveCarrier_.reset(raw)&&waveParallel_.reset(raw)))&&carrier_.reset(raw)&&modulator_.reset(raw)&&parallel_.reset(raw);}
 bool trigger(float raw,bool allowFade,bool fresh,bool resetPhase=true){return (!wave_||(waveCarrier_.trigger(raw,fresh,resetPhase)&&waveParallel_.trigger(raw,fresh,resetPhase)))&&carrier_.trigger(raw,carrierStep_,allowFade,fresh,resetPhase)&&modulator_.trigger(raw,modStep_,allowFade,fresh,resetPhase)&&parallel_.trigger(raw,parallelStep_,allowFade,fresh,resetPhase);}
 // Off-RT diagnostic/setup state, never inferred from preset names. Native cold
 // cache indices are heap-dependent in the measured build; runtime defaults0.
 bool prepareColdState(int carrier=0,int mod=0,int parallel=0){
  for(int i:{carrier,mod,parallel})if(i< -1||i>=163840)return false;
  carrierIndex_=carrier;modIndex_=mod;parallelIndex_=parallel;carrierStep_=modStep_=parallelStep_=0;pitchState_=0;pitchInvalid_=false;return reset(0);
 }
 // Native unison slot activated on a held note (count increase): phases 0, smoothed pitch of slot 0 (native_unison_slot_scan.cpp).
 bool startUnisonSlot(const FixedSineFM&first){pitchState_=first.pitchState_;pitchInvalid_=first.pitchInvalid_;return reset(0);}
 // Finite representation of Native's persistent exceptional pitch smoother.
 // The caller supplies provenance; raw nonfinite numeric inputs still fail validation.
 void markPitchInvalid(){pitchInvalid_=true;}
 bool pitchInvalid()const{return pitchInvalid_;}
 float parallelPhaseRaw()const{return wave_?waveParallel_.phaseRaw():parallel_.phaseRaw();}
 float modPhaseRaw()const{return modulator_.phaseRaw();}float carrierPhaseRaw()const{return wave_?waveCarrier_.phaseRaw():carrier_.phaseRaw();}
 bool process(float pitch,float tuning,float amount,float frequency,float mix,const PitchLookup&lookup,float&out){
  for(float v:{pitch,tuning,amount,frequency,mix})if(!std::isfinite(v))return false;
  if(amount<0||amount>1||frequency<0||frequency>1||!std::isfinite(mix)||mix<0||mix>1)return false;
  // Native common FM adds a0.2 one-pole on normalized pitch before both paths.
  if(!pitchInvalid_){float change=pitch-pitchState_;change=change*.2f;pitchState_=change+pitchState_;}pitch=pitchState_;
  float modPitch=frequency*.37795275f;modPitch=modPitch+pitch;modPitch=modPitch*127.f;modPitch=modPitch+tuning;
  float carrierPitch=pitch*127.f;carrierPitch=carrierPitch+tuning;
  modPitch=pitchInvalid_?0.f:std::clamp(modPitch,0.f,127.f);carrierPitch=pitchInvalid_?0.f:std::clamp(carrierPitch,0.f,127.f);
  int modIndex,carrierIndex;if(lookup.sampleRate()!=sampleRate_||!PitchLookup::index(modPitch,modIndex)||!PitchLookup::index(carrierPitch,carrierIndex))return false;
  // With zeroed cold caches, initial MIDI0 reuses a zero step. Native indices
  // can be nonzero/uninitialized; explicit diagnostic initialization is separate.
  if(modIndex!=modIndex_){modIndex_=modIndex;modStep_=lookup.atIndex(modIndex);}
  if(modIndex!=parallelIndex_){parallelIndex_=modIndex;parallelStep_=lookup.atIndex(modIndex);}
  if(carrierIndex!=carrierIndex_){carrierIndex_=carrierIndex;carrierStep_=lookup.atIndex(carrierIndex);}
  float mod;if(!modulator_.process(modStep_,0,mod))return false;float units=amount*mod;units=units*4096.f;float carrier;
  if(wave_){if(!waveCarrier_.process(*wave_,carrierPitch,units,lookup,carrier))return false;}else if(!carrier_.process(carrierStep_,units,carrier))return false;
  float remaining=1.f-mix;carrier=remaining*carrier;float parallel;if(wave_){if(!waveParallel_.process(*wave_,modPitch,0,lookup,parallel))return false;}else if(!parallel_.process(parallelStep_,0,parallel))return false;parallel=mix*parallel;out=parallel+carrier;return true;
 }
 // Native parallel -> Sin modulator -> carrier passes, per unison slot.
 bool renderBlock(const float*pitch,const float*amount,const float*frequency,float tuning,float mix,const int*triggers,int frames,const OscillatorPhaseInput&input,const PitchLookup&lookup,float*out,const float*mixByFrame=nullptr,const bool*invalidPitch=nullptr){
  if(!pitch||!amount||!frequency||!triggers||!out||frames<1||frames>256||lookup.sampleRate()!=sampleRate_||!std::isfinite(tuning)||!std::isfinite(mix)||mix<0||mix>1)return false;
  if(mixByFrame)for(int i=0;i<frames;i++){float value=mixByFrame[i];if(!std::isfinite(value)||value<0||value>1)return false;}
  // Native FM helpers/inlined Sin treat mode1 as free run, without drawing a phase.
  auto phase=input;if(phase.mode==PhaseStartMode::Coherent)phase.mode=PhaseStartMode::FreeRun;
  beginBlock();float carrierPitch[256],modPitch[256],modulation[256],parallel[256];
  for(int i=0;i<frames;i++){
   if(!std::isfinite(pitch[i])||!std::isfinite(amount[i])||amount[i]<0||amount[i]>1||!std::isfinite(frequency[i])||frequency[i]<0||frequency[i]>1)return false;
   if(invalidPitch&&invalidPitch[i])pitchInvalid_=true;
   if(pitchInvalid_){modPitch[i]=carrierPitch[i]=0.f;continue;}
   float change=pitch[i]-pitchState_;change=change*.2f;pitchState_=change+pitchState_;
   float mod=frequency[i]*.37795275f;mod=mod+pitchState_;mod=mod*127.f;mod=mod+tuning;modPitch[i]=std::clamp(mod,0.f,127.f);
   float carrier=pitchState_*127.f;carrier=carrier+tuning;carrierPitch[i]=std::clamp(carrier,0.f,127.f);
  }
  for(int i=0;i<frames;i++){
   if(triggers[i]==1&&!(wave_?waveParallel_.triggerFrom(phase):parallel_.triggerFrom(phase,parallelStep_)))return false;
   int index;if(!PitchLookup::index(modPitch[i],index))return false;if(index!=parallelIndex_){parallelIndex_=index;parallelStep_=lookup.atIndex(index);}
   if(wave_){if(!waveParallel_.process(*wave_,modPitch[i],0,lookup,parallel[i]))return false;}else if(!parallel_.process(parallelStep_,0,parallel[i]))return false;
  }
  for(int i=0;i<frames;i++){
   if(triggers[i]==1&&!modulator_.triggerFrom(phase,modStep_))return false;
   int index;if(!PitchLookup::index(modPitch[i],index))return false;if(index!=modIndex_){modIndex_=index;modStep_=lookup.atIndex(index);}
   float value;if(!modulator_.process(modStep_,0,value))return false;value=amount[i]*value;modulation[i]=value*4096.f;
  }
  for(int i=0;i<frames;i++){
   if(triggers[i]==1&&!(wave_?waveCarrier_.triggerFrom(phase):carrier_.triggerFrom(phase,carrierStep_)))return false;
   int index;if(!PitchLookup::index(carrierPitch[i],index))return false;if(index!=carrierIndex_){carrierIndex_=index;carrierStep_=lookup.atIndex(index);}
   float value;if(wave_){if(!waveCarrier_.process(*wave_,carrierPitch[i],modulation[i],lookup,value))return false;}else if(!carrier_.process(carrierStep_,modulation[i],value))return false;
   float blend=mixByFrame?mixByFrame[i]:mix;value=(1.f-blend)*value;float other=blend*parallel[i];out[i]=other+value;
  }return true;
 }

};
}



// ---- prepared_waves.h ----


#include <memory>
namespace spirebridge {
// One owner per engine; all voices borrow immutable, stable table addresses.
// prepare() is off RT only. Lookup allocates nothing and takes no locks.
class PreparedWaves {
 bool nativeGrid_=true;std::unique_ptr<PrimaryWaveBank>primary_;
 std::array<std::unique_ptr<HarmonicWave>,49> waves_{};
 public:
 explicit PreparedWaves(bool nativeGrid=true):nativeGrid_(nativeGrid){}
 bool prepare(int id){if(id<0||id>=49)return false;if(waves_[id])return true;auto wave=std::make_unique<HarmonicWave>();if(!wave->prepare(id,nativeGrid_))return false;waves_[id]=std::move(wave);return true;}
 bool preparePrimary(){if(primary_)return true;auto bank=std::make_unique<PrimaryWaveBank>();if(!bank->prepare(nativeGrid_))return false;primary_=std::move(bank);return true;}
 const PrimaryWaveBank*primary()const{return primary_.get();}
 const HarmonicWave*get(int id)const{return id>=0&&id<49?waves_[id].get():nullptr;}
 std::size_t preparedBytes()const{std::size_t bytes=primary_?sizeof(PrimaryWaveBank):0;for(const auto&w:waves_)if(w)bytes+=sizeof(HarmonicWave);return bytes;}
};
}



// ---- am_sync_sine.h ----



#include <algorithm>
namespace spirebridge {
// Scoped AM/Sync primary/selected-wave blend,count1,Ana0, owner phase/KEY policy,
// INVoff. Wave0 has an analytic Sin path; other models are borrowed immutable tables.
// Partial WTmix requires a borrowed prepared PrimaryWaveBank; phase pools/unison remain separate.
class AMSyncSine {
 SelectedWave selected_;const HarmonicWave*wave_=nullptr;float sampleRate_=48000;
 FadingPhaseModulatedSine master_,carrier_;float masterStep_=0,carrierStep_=0;int masterIndex_=0,carrierIndex_=0;
 public:
 void setAntiClick(bool a){selected_.setAntiClick(a);}
 bool selectWave(const HarmonicWave&wave){if(!wave_||wave.wave()<0)return false;wave_=&wave;selected_.primeColdWave(wave);return true;}
 bool prepareColdState(){masterIndex_=carrierIndex_=0;masterStep_=carrierStep_=0;return reset(0);}
 bool prepare(float rate,bool antiClick=false){if(!master_.prepare(rate)||!carrier_.prepare(rate))return false;carrier_.initialWaveTransition(antiClick);sampleRate_=rate;return true;}
 bool bindWave(const HarmonicWave*wave,bool antiClick,const PrimaryWaveBank*primary=nullptr){wave_=wave;return !wave_?!primary:(selected_.prepare(*wave_,0,antiClick,sampleRate_)&&selected_.bindPrimary(primary));}
 void beginBlock(){selected_.beginBlock();master_.beginBlock();carrier_.beginBlock();}
 bool reset(float phase){return (!wave_||selected_.reset(phase))&&master_.reset(phase)&&carrier_.reset(phase);}
 bool trigger(float phase,bool antiClick,bool fresh,bool resetPhase=true){return (!wave_||selected_.trigger(phase,fresh,resetPhase))&&master_.trigger(phase,masterStep_,antiClick,fresh,resetPhase)&&carrier_.trigger(phase,carrierStep_,antiClick,fresh,resetPhase);}
 float masterPhaseRaw()const{return master_.phaseRaw();}float carrierPhaseRaw()const{return wave_?selected_.phaseRaw():carrier_.phaseRaw();}
 bool process(float pitch,float tuning,float frequency,const PitchLookup&lookup,float&out,float amount=0,float mix=1,bool invalidPitch=false){
  if((!wave_&&mix!=1)||!std::isfinite(pitch)||!std::isfinite(tuning)||!std::isfinite(frequency)||frequency<0||frequency>1||lookup.sampleRate()!=sampleRate_)return false;
  float masterPitch=pitch*127.f;masterPitch=masterPitch+tuning;masterPitch=invalidPitch?0.f:std::clamp(masterPitch,0.f,127.f);
  float carrierPitch=frequency*.56692916f;carrierPitch=carrierPitch+pitch;carrierPitch=carrierPitch*127.f;carrierPitch=carrierPitch+tuning;carrierPitch=invalidPitch?0.f:std::clamp(carrierPitch,0.f,127.f);
  int masterIndex,carrierIndex;if(!PitchLookup::index(masterPitch,masterIndex)||!PitchLookup::index(carrierPitch,carrierIndex))return false;
  if(masterIndex!=masterIndex_){masterIndex_=masterIndex;masterStep_=lookup.atIndex(masterIndex);}
  float before=master_.phaseRaw(),window;if(!master_.process(masterStep_,0,window,3072))return false;window=window*.5f;window=window+.5f;
  if(master_.phaseRaw()<before&&!(wave_?selected_.syncResetCurrent():carrier_.syncResetCurrent()))return false; // same-sample sync before carrier lookup
  if(carrierIndex!=carrierIndex_){carrierIndex_=carrierIndex;carrierStep_=lookup.atIndex(carrierIndex);}
  float value;if(wave_){if(!selected_.process(*wave_,carrierPitch,0,lookup,value,2048,amount,mix))return false;}else if(!carrier_.process(carrierStep_,0,value,2048))return false;out=value*window;return true;
 }
 // Native master pass builds window/sync buffers before the carrier pass.
 bool renderBlock(const float*pitch,const float*amount,const float*frequency,float tuning,float mix,const int*triggers,int frames,const OscillatorPhaseInput&phase,const PitchLookup&lookup,float*out,const float*mixByFrame=nullptr,const bool*invalidPitch=nullptr){
  if(!pitch||!amount||!frequency||!triggers||!out||frames<1||frames>256||lookup.sampleRate()!=sampleRate_||(!wave_&&mix!=1))return false;
  if(mixByFrame)for(int i=0;i<frames;i++){float value=mixByFrame[i];if(!std::isfinite(value)||value<0||value>1||(!wave_&&value!=1))return false;}
  beginBlock();float window[256],carrierPitch[256];bool sync[256];
  for(int i=0;i<frames;i++){
   if(!std::isfinite(pitch[i])||!std::isfinite(tuning)||!std::isfinite(frequency[i])||frequency[i]<0||frequency[i]>1)return false;
   if(triggers[i]==1&&!master_.triggerFrom(phase,masterStep_))return false;
   float midi=pitch[i]*127.f;midi=midi+tuning;midi=invalidPitch&&invalidPitch[i]?0.f:std::clamp(midi,0.f,127.f);int index;if(!PitchLookup::index(midi,index))return false;if(index!=masterIndex_){masterIndex_=index;masterStep_=lookup.atIndex(index);}
   float before=master_.phaseRaw(),value;if(!master_.process(masterStep_,0,value,3072))return false;value=value*.5f;window[i]=value+.5f;sync[i]=master_.phaseRaw()<before;
   midi=frequency[i]*.56692916f;midi=midi+pitch[i];midi=midi*127.f;midi=midi+tuning;carrierPitch[i]=invalidPitch&&invalidPitch[i]?0.f:std::clamp(midi,0.f,127.f);
  }
  for(int i=0;i<frames;i++){
   if(triggers[i]==1&&!(wave_?selected_.triggerFrom(phase):carrier_.triggerFrom(phase,carrierStep_)))return false;
   if(sync[i]&&!(wave_?selected_.syncResetCurrent():carrier_.syncResetCurrent()))return false;
   int index;if(!PitchLookup::index(carrierPitch[i],index))return false;if(index!=carrierIndex_){carrierIndex_=index;carrierStep_=lookup.atIndex(index);}
   float value;if(wave_){if(!selected_.process(*wave_,carrierPitch[i],0,lookup,value,2048,amount[i],mixByFrame?mixByFrame[i]:mix))return false;}else if(!carrier_.process(carrierStep_,0,value,2048))return false;out[i]=value*window[i];
  }return true;
 }

};
}




// ---- envelope.h ----

// ---- envelope_duration.h ----

#include <algorithm>
#include <cmath>
namespace spirebridge {
// Recovered normalized time law, shared by envelope timing controls.
// One-sample minimum plus 44 seconds times a linearly interpolated 32-point curve.
// Confirmed for linear attack at 1001 knob positions at 48 kHz.
inline float envelopeTimeCurve(float normalized){
 static constexpr float curve[32]={0,.0003f,.0005f,.0007f,.0009f,.0012f,.0015f,.002f,.0028f,.0039f,.0054f,.0074f,.01f,.0135f,.018f,.0238f,.0312f,.0404f,.052f,.0664f,.0849f,.1075f,.1359f,.171f,.2154f,.2705f,.3392f,.4249f,.5308f,.6602f,.8169f,1};
 if(!std::isfinite(normalized))normalized=0;
 float p=std::clamp(normalized,0.f,1.f)*31;int i=std::min(30,int(p));float v=curve[i]+(curve[i+1]-curve[i])*(p-i);return v;
}
inline double envelopeDurationSeconds(float normalized,double sampleRate=48000){
 if(!std::isfinite(sampleRate)||sampleRate<=0)sampleRate=48000;
 return 1/sampleRate+double(envelopeTimeCurve(normalized))*44.;
}
}



// ---- envelope_curves.h ----

// Scalar envelope-shaping curves, 32 linear interpolation nodes each. No audio data.
namespace spirebridge { namespace envelope_curves {
inline constexpr float attack2[32]={0.0f,0.128099993f,0.215800002f,0.284999996f,0.344099998f,0.395099998f,0.441000015f,0.482800007f,0.521200001f,0.556699991f,0.5898f,0.620899975f,0.650099993f,0.677699983f,0.70389998f,0.728699982f,0.752300024f,0.774699986f,0.79610002f,0.816500008f,0.836000025f,0.854700029f,0.872600019f,0.889699996f,0.906099975f,0.921700001f,0.936600029f,0.950800002f,0.964299977f,0.977100015f,0.989099979f,1.0f};
inline constexpr float attack1[32]={0.0f,0.0083999997f,0.0177999996f,0.0285f,0.0410000011f,0.055399999f,0.0715999976f,0.0898000002f,0.110399999f,0.133499995f,0.159500003f,0.188700005f,0.221200004f,0.257499993f,0.298500001f,0.343600005f,0.3935f,0.447600007f,0.505500019f,0.565900028f,0.626699984f,0.685899973f,0.741299987f,0.791499972f,0.835900009f,0.87379998f,0.906499982f,0.933399975f,0.955799997f,0.974099994f,0.988699973f,1.0f};
inline constexpr float decay2[32]={0.0f,0.1884f,0.333200008f,0.445899993f,0.536000013f,0.60860002f,0.668099999f,0.717400014f,0.759199977f,0.794200003f,0.824400008f,0.849799991f,0.871800005f,0.890799999f,0.907299995f,0.921599984f,0.933899999f,0.944599986f,0.953800023f,0.961799979f,0.968599975f,0.974600017f,0.979700029f,0.984099984f,0.987800002f,0.990800023f,0.993300021f,0.995400012f,0.997200012f,0.998399973f,0.999300003f,1.0f};
inline constexpr float decay1[32]={0.0f,0.0104999999f,0.0209999997f,0.0328000002f,0.0449000001f,0.0581f,0.071800001f,0.0864000022f,0.101999998f,0.118100002f,0.135800004f,0.154100001f,0.1734f,0.194199994f,0.216000006f,0.238900006f,0.263500005f,0.289600015f,0.317200005f,0.346599996f,0.377900004f,0.411300004f,0.447100013f,0.485500008f,0.526899993f,0.571799994f,0.620999992f,0.675199986f,0.735700011f,0.804799974f,0.887300014f,1.0f};
inline constexpr float decay0[32]={0.0f,0.0978000015f,0.178200006f,0.247999996f,0.308999985f,0.364199996f,0.414600015f,0.460999995f,0.503600001f,0.54339999f,0.580600023f,0.61559999f,0.648500025f,0.6796f,0.708899975f,0.736699998f,0.763000011f,0.787899971f,0.811500013f,0.833800018f,0.855000019f,0.875f,0.89380002f,0.91140002f,0.927900016f,0.943199992f,0.957300007f,0.970000029f,0.98119998f,0.99059999f,0.997399986f,1.0f};
inline constexpr float punch[32]={1.0f,0.933399975f,0.865999997f,0.798099995f,0.729900002f,0.662f,0.594799995f,0.529200017f,0.465999991f,0.406300008f,0.350800008f,0.300000012f,0.254599988f,0.214699998f,0.1796f,0.149599999f,0.123499997f,0.1017f,0.0829000026f,0.0669f,0.0535999984f,0.0423999988f,0.0329999998f,0.0252f,0.0187999997f,0.0135000004f,0.0092000002f,0.00600000005f,0.00359999994f,0.00179999997f,0.000699999975f,0.0f};
inline constexpr float slope2[32]={0.0f,0.136500001f,0.268400013f,0.388300002f,0.489399999f,0.568700016f,0.628199995f,0.673099995f,0.707499981f,0.734600008f,0.757099986f,0.775699973f,0.791999996f,0.806599975f,0.819899976f,0.832199991f,0.843800008f,0.854900002f,0.865700006f,0.87620002f,0.886500001f,0.896799982f,0.906899989f,0.917100012f,0.927200019f,0.937399983f,0.947600007f,0.957899988f,0.968299985f,0.978799999f,0.989400029f,1.0f};
inline constexpr float slope1[32]={0.0f,0.0057000001f,0.0115f,0.0175000001f,0.0236000009f,0.0299999993f,0.0366999991f,0.0436999984f,0.0511000007f,0.0590000004f,0.0675000027f,0.0766000003f,0.0864999965f,0.0973000005f,0.109300002f,0.122599997f,0.137400001f,0.154100001f,0.173099995f,0.194999993f,0.219999999f,0.2491f,0.282999992f,0.323000014f,0.369899988f,0.425199986f,0.49059999f,0.567499995f,0.656899989f,0.759199977f,0.873899996f,1.0f};
inline constexpr float release2[32]={0.0f,0.278600007f,0.49149999f,0.636399984f,0.73360002f,0.799700022f,0.847100019f,0.882000029f,0.907700002f,0.9278f,0.943000019f,0.954900026f,0.964399993f,0.971899986f,0.977900028f,0.982599974f,0.986400008f,0.989400029f,0.99180001f,0.993600011f,0.995000005f,0.996200025f,0.996999979f,0.997699976f,0.998199999f,0.998600006f,0.998899996f,0.999199986f,0.99940002f,0.999599993f,0.999800026f,1.0f};
inline constexpr float release1[32]={0.0f,0.00079999998f,0.00159999996f,0.00219999999f,0.00260000001f,0.00289999996f,0.00310000009f,0.00319999992f,0.00329999998f,0.00329999998f,0.00350000011f,0.0037f,0.00410000002f,0.00490000006f,0.00600000005f,0.00779999979f,0.0102000004f,0.0137f,0.0185000002f,0.0250000004f,0.0337999985f,0.0454999991f,0.0617000014f,0.0828000009f,0.112099998f,0.151800007f,0.206499994f,0.282599986f,0.390599996f,0.541199982f,0.744700015f,1.0f};
inline constexpr float release0[32]={0.0f,0.105599999f,0.199100003f,0.281199992f,0.354600012f,0.4208f,0.480800003f,0.534799993f,0.583899975f,0.628799975f,0.669700027f,0.707199991f,0.741400003f,0.772700012f,0.801199973f,0.827099979f,0.850600004f,0.871900022f,0.891099989f,0.908399999f,0.923900008f,0.937699974f,0.949899971f,0.960300028f,0.969399989f,0.977100015f,0.983399987f,0.988499999f,0.992600024f,0.995599985f,0.997900009f,1.0f};
}}


namespace spirebridge {
struct EnvelopeSettings {
 float attack=0,decay=0,sustain=1,slopeTime=0,slopeLevel=0,release=.07f;
 int attackCurve=0,decayCurve=0,slopeCurve=0,releaseCurve=0;
};
// Independent six-state ADSlopeR control generator. No audio sample playback.
// MIDI voice allocation, velocity matrix and anti-click retrigger policy belong to the caller.
class Envelope {
 public:enum Stage {Idle,Attack,Decay,Slope,Sustain,Release};
 private:
 EnvelopeSettings settings{};Stage stage_=Idle,releasedFrom_=Idle;bool fresh_=true;float attackOrigin_=0,value_=0,progress=0,start=0,delta=0,punchPhase=0,punchIncrement=86.1328125f/48000.f;
 float invAttack=1,invDecay=1,invSlope=1,invRelease=1,attackStep=1;
 static float shape(const float*table,float p){p=std::clamp(p,0.f,1.f)*31;int i=std::min(30,int(p));return table[i]+(table[i+1]-table[i])*(p-i);}
 float heldTarget()const{return invSlope==1?settings.sustain:settings.slopeLevel;}
 void enterDecay(){stage_=Decay;start=1;delta=settings.sustain-1;punchPhase=0;}
 void enterSlope(){stage_=Slope;start=settings.sustain;delta=heldTarget()-settings.sustain;}
 void clearState(){stage_=Idle;attackOrigin_=value_=progress=start=delta=punchPhase=0;}
 public:
 bool configure(const EnvelopeSettings&s,float sampleRate=48000){
  const float values[]={s.attack,s.decay,s.sustain,s.slopeTime,s.slopeLevel,s.release};for(float v:values)if(!std::isfinite(v)||v<0||v>1){reset();return false;}
  for(int c:{s.attackCurve,s.decayCurve,s.slopeCurve,s.releaseCurve})if(c<0||c>2){reset();return false;}
  if(!std::isfinite(sampleRate)||sampleRate<=0){reset();return false;}settings=s;
  auto rate=[sampleRate](float x){return 1.f/(1.f+(44.f*sampleRate)*envelopeTimeCurve(x));};invAttack=rate(s.attack);invDecay=rate(s.decay);invSlope=rate(s.slopeTime);invRelease=rate(s.release);punchIncrement=86.1328125f/sampleRate;return true;
 }
 void reset(){clearState();fresh_=true;}
 void noteOn(bool fromCurrent=false,bool antiClickRetrigger=false){fresh_=stage_==Idle;attackOrigin_=stage_==Idle?0.f:value_;attackStep=fromCurrent&&antiClickRetrigger?std::min(invAttack,.032f):invAttack;if(!fromCurrent)value_=0;stage_=Attack;progress=0;start=value_;delta=(invDecay==1?settings.sustain:1)-start;}
 float attackStart_=0,attackDelta_=0;
 void noteOff(){if(stage_!=Idle){if(stage_==Attack){attackStart_=start;attackDelta_=delta;}releasedFrom_=stage_;stage_=Release;progress=0;start=value_;delta=-value_;}}
 // Live Poly->Mono (VoiceEngine::setVoiceModeLive): a note released during its attack and taken over by the mono voice
 // releases from sustain+(1-sustain)*value (measured; rel .0002 left for sustain<1, exact for sustain 1).
 void adoptReleaseFromAttack(){if(stage_==Release&&releasedFrom_==Attack){const float s=heldTarget();const float from=s+(1.f-s)*start;start=from;delta=-from;}}
 /* Live Poly->Mono with a note-on inside the switch block (measured, LIVE_MISC_2026-11-16_P2M.md): the mono envelope is the
    previous newest voice's, retriggered from its level o at that note-on; the attack (released at the block end) is redone from o. */
 void adoptAttackOrigin(float o){if(stage_==Release&&releasedFrom_==Attack&&attackDelta_!=0){const float curved=(start-attackStart_)/attackDelta_;const float d=(attackStart_+attackDelta_)-o;const float from=o+curved*d;start=from;delta=-from;}}
 Stage releasedFrom()const{return releasedFrom_;}
 // Native ENV+130 is set only on NoteOn: retain through release completion.
 bool freshAttack()const{return fresh_;}
 Stage stage()const{return stage_;}float value()const{return value_;}float progressValue()const{return progress;}float attackOriginValue()const{return attackOrigin_;}
 // Block without triggers: same per-sample recurrence as process() (Sustain: aging metric advances, value constant).
 void processBlock(float*out,int n){if(stage_==Sustain){const float v=heldTarget();float p=progress;for(int i=0;i<n;i++){p=p+.00001f;out[i]=v;}progress=p;value_=v;return;}
  for(int i=0;i<n;i++)out[i]=process();}
 float process(){
  if(stage_==Idle)return value_=0;
  if(stage_==Sustain){progress=progress+.00001f;return value_=heldTarget();} // native aging metric also drives voice stealing
  if(stage_==Attack){progress+=attackStep;if(progress>=1){progress-=1;enterDecay();}}
  if(stage_==Decay){progress+=invDecay;if(progress>=1){progress-=1;enterSlope();}}
  if(stage_==Slope){progress+=invSlope;if(progress>=1){stage_=Sustain;value_=heldTarget();}}
  if(stage_==Release){progress+=invRelease;if(progress>=1){stage_=Idle;attackOrigin_=value_=0;return 0;}}
  float curved=0;
  switch(stage_){
   case Attack:curved=settings.attackCurve==0?progress:shape(settings.attackCurve==1?envelope_curves::attack1:envelope_curves::attack2,progress);break;
   case Decay:
    if(settings.decayCurve==2){float transient=punchPhase<=1?shape(envelope_curves::punch,punchPhase):0;if(punchPhase<=1)punchPhase+=punchIncrement;float slow=shape(envelope_curves::decay2,progress)*.8f;curved=(-.2f*transient+.2f)+slow;}
    else curved=shape(settings.decayCurve==0?envelope_curves::decay0:envelope_curves::decay1,progress);break;
   case Slope:curved=settings.slopeCurve==0?progress:shape(settings.slopeCurve==1?envelope_curves::slope1:envelope_curves::slope2,progress);break;
   case Sustain:return value_=heldTarget();
   case Release:curved=shape(settings.releaseCurve==0?envelope_curves::release0:(settings.releaseCurve==1?envelope_curves::release1:envelope_curves::release2),progress);break;
   default:return value_=0;
  }
  return value_=start+curved*delta;
 }
};
}



// ---- infecto.h ----

#include <cstring>
#include <cstdint>

// ---- infecto_controls.h ----

namespace spirebridge { namespace infecto_controls {
inline const auto frequency=makeCurve<120>([](double u,double x){
 int i=int(u*119+.5);
 if(i==120)return 0.;
 if(i==119)return .738;
 double hz=std::exp2((i+(i>1?1:0))/12.);
 double w=.00077737*hz; return std::round(1e6*w*(1-w*w*(.04345+.0041*w*w)))/1e6;
});
inline const auto dampingCorrection = makeCurve<32>([](double u,double){
    int i=int(u*31+.5);
    if(i<=15){const double c[]={0.054550678547, 0.046271628976, 0.00049752821863, 0.00089963989067, 0.00015179098776, 2.8730231951e-05};double y=evalSeries(c,(2*i-15.)/15.);return y;}
    if(i<=31){const double c[]={0.34133526091, 0.32929512319, 0.14026883063, 0.059199963846, 0.025789846276, 0.01189040442, 0.0056862311311, 0.0027823602956, 0.0012198220929, 0.00053213836356};double y=evalSeries(c,(2*i-47.)/15.);return y;}
    return 0.917999983;
});
}}


#include <cmath>
#include <algorithm>
namespace spirebridge {
// Independent Infecto state-variable filter: four substeps, averaged output.
// LP / BP / HP / notch share the same running state. MIDI reset policy is external.
class Infecto {
 struct State {float low=0,high=0,band=0,notch=0;};State state[2];
 float coefficient=0,damping=1,gain=1;int mode_=0;bool enabled=false;
 static float curve(const float*t,int size,float p){p*=size-1;int i=std::min(size-2,int(p));return t[i]+(t[i+1]-t[i])*(p-i);}
 float channel(float x,State&s){float result=0;for(int step=0;step<4;step++){
  float v=x-damping*s.band;s.notch=v;s.low=coefficient*s.band+s.low;s.high=v-s.low;s.band=coefficient*s.high+s.band;
  float output=mode_==0?s.low:(mode_==1?s.band:(mode_==2?s.high:s.notch));float part=output*.25f;result=step==0?part:part+result;
 }return result*gain;}
 public:
 // Same inputs (exact bits) as the last successful configure: the coefficients are unchanged (per-sample control calls).
 uint32_t lastCut_=0xffffffffu,lastRes_=0xffffffffu,lastRate_=0xffffffffu;int lastMode_=-1;
 bool configure(float cutoff,float resonance,int mode=0,float sampleRate=48000){
  {uint32_t c,r,q;std::memcpy(&c,&cutoff,4);std::memcpy(&r,&resonance,4);std::memcpy(&q,&sampleRate,4);
   if(enabled&&c==lastCut_&&r==lastRes_&&q==lastRate_&&mode==lastMode_)return true;lastCut_=c;lastRes_=r;lastRate_=q;lastMode_=mode;}
  enabled=false;if(!std::isfinite(cutoff)||!std::isfinite(resonance)||!std::isfinite(sampleRate)||cutoff<0||cutoff>1||resonance<0||resonance>1||mode<0||mode>3||sampleRate<32000||sampleRate>192000)return false;
  coefficient=curve(infecto_controls::frequency,120,cutoff);if(sampleRate!=44100)coefficient*=44100.f/sampleRate;
  float mapped=curve(infecto_controls::dampingCorrection,32,cutoff);float combined=(1-resonance)*mapped;combined+=resonance;damping=1.85f-combined*1.8469f;gain=1-resonance*.75f;mode_=mode;enabled=true;return true;
 }
 void reset(){state[0]=State{};state[1]=State{};}
 void process(float&left,float&right){if(!enabled){left=right=0;return;}left=channel(left,state[0]);right=channel(right,state[1]);}
};
}



// ---- equalizer.h ----

// ---- equalizer_controls.h ----

namespace spirebridge { namespace equalizer_controls {
inline const auto frequency=makeCurve<120>([](double u,double x){return 440*std::exp2((119*u-53)/12);});
inline const auto q = makeCurve<128>([](double u,double x){
 if(u==0)return 0.0829999968;
 if(u==1)return 4.0;
 const double a[]={1.02054562, 1.51031709, 0.881783109, 0.43109555, 0.154707245, 0.0325434413, -0.00756281889, -0.013010286, -0.00838552514, -0.00330590787, -0.000620995309, 0.000448755404};
 double b=0,c=0;
 for(int k=11;k>0;--k){double z=2*x*b-c+a[k]; c=b;b=z;}
 double y=x*b-c+a[0];
 return std::clamp(y,0.0829999968,4.0);
});
inline const auto gain = makeCurve<32>([](double u,double x){
 if(u==0)return -20.0;
 if(u==1)return 20.0;
 const double a[]={1.33818544e-15, 21.4241762, 8.25906133e-16, -1.52739408, -3.26895347e-15, 0.113646706, -4.62474408e-15, -0.0100032211, -2.98426177e-15, 0.000595023718, -2.40855593e-15, -0.00112672915};
 double b=0,c=0;
 for(int k=11;k>0;--k){double z=2*x*b-c+a[k]; c=b;b=z;}
 double y=x*b-c+a[0];
 return std::clamp(y,-20.0,20.0);
});
}}


#include <cmath>
#include <algorithm>
namespace spirebridge {
// Shared EQ band. Knobs are normalized; mode 6 peak, 7 low shelf, 8 high shelf.
// Coefficients change without clearing history. No allocation in configure/process.
class EqualizerBand {
 struct State {float x1=0,x2=0,y1=0,y2=0;} state[2];
 float b0=1,b1=0,b2=0,a1=0,a2=0;bool enabled=false,coefficientsReady_=false;float cachedFrequency_=0,cachedQ_=0,cachedGain_=0,cachedRate_=0;int cachedMode_=-1;
 static float curve(const float*t,int n,float x){float p=x*(n-1);int i=std::min(n-2,int(p));return t[i]+(t[i+1]-t[i])*(p-i);}
 float channel(float x,State&s){float y=b0*x;y=b1*s.x1+y;y=b2*s.x2+y;float feedback=a1*s.y1+a2*s.y2;y-=feedback;s.x2=s.x1;s.x1=x;s.y2=s.y1;s.y1=y;return y;}
 public:
 bool configure(float frequency,float q,float gain,int mode,float sampleRate=48000){enabled=false;
  if(!std::isfinite(frequency)||!std::isfinite(q)||!std::isfinite(gain)||!std::isfinite(sampleRate)||frequency<0||frequency>1||q<0||q>1||gain<0||gain>1||mode<6||mode>8||sampleRate<44100||sampleRate>192000)return false;
  if(coefficientsReady_&&frequency==cachedFrequency_&&q==cachedQ_&&gain==cachedGain_&&sampleRate==cachedRate_&&mode==cachedMode_){enabled=true;return true;}
  double hz=curve(equalizer_controls::frequency,120,frequency),quality=curve(equalizer_controls::q,128,q),db=curve(equalizer_controls::gain,32,gain);
  double A=std::exp2(db*0.08304820237218406),w=hz*6.283185307179586/sampleRate,s=std::sin(w),c=std::cos(w),alpha=s/(quality+quality);
  double B0,B1,B2,A0,A1,A2;
  if(mode==6){B0=1+alpha*A;B1=-2*c;B2=1-alpha*A;A0=1+alpha/A;A1=B1;A2=1-alpha/A;}
  else {double sum=A+1,diff=A-1,dc=diff*c,sc=sum*c,beta=(std::sqrt(A)/quality)*s;
   if(mode==7){B0=(sum-dc+beta)*A;B1=(diff-sc)*(A+A);B2=(sum-dc-beta)*A;A0=sum+dc+beta;A1=(diff+sc)*-2;A2=sum+dc-beta;}
   else{B0=(sum+dc+beta)*A;B1=(diff+sc)*(-2*A);B2=(sum+dc-beta)*A;A0=sum-dc+beta;A1=(diff-sc)*2;A2=sum-dc-beta;}
  }
  // Original rounds unnormalized coefficients to float before double division.
  double inverse=1/double(float(A0));b0=float(double(float(B0))*inverse);b1=float(double(float(B1))*inverse);b2=float(double(float(B2))*inverse);a1=float(double(float(A1))*inverse);a2=float(double(float(A2))*inverse);cachedFrequency_=frequency;cachedQ_=q;cachedGain_=gain;cachedRate_=sampleRate;cachedMode_=mode;coefficientsReady_=true;enabled=true;return true;
 }
 void coefficients(float (&values)[5])const{values[0]=b0;values[1]=b1;values[2]=b2;values[3]=a1;values[4]=a2;}
 void reset(){state[0]=State{};state[1]=State{};}
 void process(float&left,float&right){if(!enabled){left=right=0;return;}left=channel(left,state[0]);right=channel(right,state[1]);}
};
struct EqualizerSettings {float frequency[3]={.2f,.5f,.8f},q[3]={.5f,.5f,.5f},gain[3]={.5f,.5f,.5f};bool active=true;};
class Equalizer {
 EqualizerBand bands[3];bool active=false,valid=false;
 public:
 bool configure(const EqualizerSettings&s,float sr=48000){valid=false;active=s.active;
  for(int i=0;i<3;i++)if(!bands[i].configure(s.frequency[i],s.q[i],s.gain[i],i==0?7:(i==1?6:8),sr))return false;
  valid=true;return true;
 }
 void reset(){for(auto&b:bands)b.reset();}
 bool passThrough()const{return valid&&!active;}
 void process(float&l,float&r){if(!valid){l=r=0;return;}if(active)for(auto&b:bands)b.process(l,r);}
};
}



// ---- oscillator_mixer.h ----

#include <algorithm>
#include <cmath>
namespace spirebridge {
struct FilterBuses {float left1=0,right1=0,left2=0,right2=0;};
// Oscillator balance pan and dual-filter send, measured from the common mixer.
// Does not apply master volume, amplitude envelope or final filter topology.
inline float oscillatorLevel(float knob){return std::isfinite(knob)?std::clamp(knob-.03f,0.f,1.f):0;}
inline bool mixOscillator(FilterBuses&b,float left,float right,float level,float pan,float send){
 for(float v:{level,pan,send})if(!std::isfinite(v)||v<0||v>1)return false;
 float p=pan+pan;float l=std::min(2.f-p,1.f)*(left*level),r=std::min(p,1.f)*(right*level);
 float s=send+send,a=std::min(2.f-s,1.f),z=std::min(s,1.f);
 b.left1=a*l+b.left1;b.right1=a*r+b.right1;b.left2=z*l+b.left2;b.right2=z*r+b.right2;return true;
}
}



// ---- filter_routing.h ----



// ---- perfecto.h ----

// ---- perfecto_controls.h ----

namespace spirebridge { namespace perfecto_controls {
inline const auto frequency = makeCurve<120>([](double u,double){
    int i=int(u*119+.5);
    if(i<=85){const double c[]={-4.5961455226, 2.4834358974, 0.015383179431, 0.0065929153606, 0.0022470508917, 0.00067056187908, 0.00011633668665};double y=evalSeries(c,(2*i-85.)/85.);return std::exp(y);}
    if(i<=105){const double c[]={-1.4031137197, 0.62969099863, 0.0067681200012, -0.0016138483485, -0.0016032162249, -0.0011029176738};double y=evalSeries(c,(2*i-191.)/19.);return std::exp(y);}
    if(i<=118){const double c[]={-0.33856931441, 0.34110231024, -0.0027356552029, -0.0018007944849, -0.010008241367, 0.0049425595005, -0.0053039001037, 0.0045268303984, -0.0052390630698};double y=evalSeries(c,(2*i-224.)/12.);return std::exp(y);}
    return 1.0;
});
inline const auto resonance = makeCurve<32>([](double u,double){
    int i=int(u*31+.5);
    if(i<=19){const double c[]={1.2537671109, -0.16845504188, -0.041908436938, -0.0023513579349, 0.00082755243448, 0.00040637590777, 0.00011379621388};double y=evalSeries(c,(2*i-19.)/19.);return y;}
    if(i<=28){const double c[]={0.93443105174, -0.048226653766, 0.028133944757, 0.0017000128879, -0.00076501639872, 2.6671877901e-05};double y=evalSeries(c,(2*i-48.)/8.);return y;}
    if(i<31)return .9156-.0042*(i-29);
    return 0.99180001;
});
inline const auto makeup = makeCurve<32>([](double u,double x){
 if(u==0)return 6.0;
 if(u==1)return 0.864000022;
 const double a[]={3.96554919, -2.6790605, -0.571263076, 0.125028783, 0.0424803868, -0.0162891654, -0.0053695129, 0.0028250225, 0.000756305752, -0.000533797754, -0.000172950433};
 double b=0,c=0;
 for(int k=10;k>0;--k){double z=2*x*b-c+a[k]; c=b;b=z;}
 double y=x*b-c+a[0];
 return std::clamp(y,0.864000022,6.0);
});
inline const auto makeupCascade = makeCurve<32>([](double u,double x){
 if(u==0)return 3.5;
 if(u==1)return 0.504000008;
 const double a[]={2.71679553, -1.33368252, -0.717837158, -0.180604, -0.00191342256, 0.0166652003, 0.00575598383, -0.000193236773, -0.000851295036, -0.000238795251, 1.50051134e-05};
 double b=0,c=0;
 for(int k=10;k>0;--k){double z=2*x*b-c+a[k]; c=b;b=z;}
 double y=x*b-c+a[0];
 return std::clamp(y,0.504000008,3.56080008);
});
}}


#include <algorithm>
namespace spirebridge {
// Spire 1.5.10 "Perfecto" filter (type 1, kernel 0x33b9d0 + ladder stage 0x343aa0), recovered from the
// measured binary. Per sample: f = T120(cut)*44100/sr, a = f*(1.8-.8f), b = 2a-1,
// k = T32(cut)*res*(12+6x+x^2)/(12-6x+x^2) with x = 1.3862489*(1-a). Ladder stage: u = x-k*y4;
// four one-zero/one-pole sections v=(in_prev+in)*a-out_prev*b; y4 = clamp(v4,+-1.414) - y^3/6.
// Modes: 0 LP: .5*stage(2x); 1 cascade: stage_nofb(.6x)->(y4-v1)*4.3->stage(k)->(y4-v1)*.215;
// 2 cascade: stage_nofb(.6x)->(x-y4)*4.3->stage(k)->(u-y4)*.5; 3: .5*(2x + (y4-v1)(stage(2x))).
// Output make-up: mode0 (1-.75r)(Tm(.85cut)r+1-r), mode1 (1-.75r)(Tc(cut)r+1-r), modes2/3 1-.75r.
// Bit-exact against the native kernel except where the original divides via rcpps+Newton (last bits,
// ~1e-6 relative). The native per-note state reset (trigger with a zero context flag) is NOT modelled.
class Perfecto {
 struct Stage{float o1=0,o2=0,o3=0,y4=0,i1=0,i2=0,i3=0,i4=0,v1=0,u=0;
  float process(float x,float a,float b,float k){float uu=x-k*y4;float w1=(i1+uu)*a;w1=w1-o1*b;float w2=(i2+w1)*a;w2=w2-o2*b;float w3=(i3+w2)*a;w3=w3-o3*b;float w4=(i4+w3)*a;w4=w4-y4*b;
   float y=std::min(std::max(w4,-1.414f),1.414f);float t=y*y;t=t*-.16666667f;t=t*y;t=t+y;y4=t;i1=uu;i2=w1;i3=w2;i4=w3;o1=w1;o2=w2;o3=w3;v1=w1;u=uu;return t;}};
 Stage s[4];int mode_=0;float sr_=48000;bool valid=false;
 static float curve(const float*t,int n,float p){p=std::min(std::max(p,0.f),1.f)*float(n-1);int i=int(p);if(i>n-2)i=n-2;float fr=p-float(i);return t[i]+(t[i+1]-t[i])*fr;}
 public:
 bool configure(int mode,float sampleRate=48000){valid=false;if(mode<0||mode>3||!(sampleRate>=32000&&sampleRate<=192000))return false;mode_=mode;sr_=sampleRate;valid=true;return true;}
 void reset(){for(auto&x:s)x=Stage{};}
 // In-place stereo block with per-sample cutoff/resonance in 0..1 (clamped as in the original).
 void process(float*left,float*right,const float*cutoff,const float*resonance,int frames){if(!valid||!left||!right||!cutoff||!resonance)return;
  for(int n=0;n<frames;n++){float cut=cutoff[n],res=resonance[n];float f=curve(perfecto_controls::frequency,120,cut);if(sr_!=44100.f)f*=44100.f/sr_;
   float a=f*.8f;a=1.8f-a;a=a*f;float b=a+a;b=b+-1.f;float k=curve(perfecto_controls::resonance,32,cut)*res;float x=a*1.3862489f;x=1.3862489f-x;float num=x*x+12.f,den=num;float sx=x*6.f;num=num+sx;den=den-sx;k=(k*num)/den;
   float gr=res*.75f;gr=1.f-gr;float g=gr;if(mode_<2){float t=mode_==0?curve(perfecto_controls::makeup,32,cut*.85f):curve(perfecto_controls::makeupCascade,32,cut);float r1=1.f-res;float m=t*res;m=m+r1;g=gr*m;}
   float*io[2]={left+n,right+n};
   for(int c=0;c<2;c++){float in=*io[c],out;Stage&A=s[c],&B=s[2+c];
    switch(mode_){
     case 0:{float y=A.process(in+in,a,b,k);out=y*.5f;break;}
     case 1:{float y=A.process(in*.6f,a,b,0);y=y-A.v1;y=y*4.3f;float z=B.process(y,a,b,k);z=z-B.v1;out=z*.215f;break;}
     case 2:{float y=A.process(in*.6f,a,b,0);y=A.u-y;y=y*4.3f;float z=B.process(y,a,b,k);z=B.u-z;out=z*.5f;break;}
     default:{float d=in+in;float y=A.process(d,a,b,k);y=y-A.v1;float o=d+y;out=o*.5f;break;}}
    *io[c]=out*g;}}}
};
}



// ---- acido.h ----

#include <cstring>
#include <cstdint>


// ---- acido_controls.h ----

namespace spirebridge { namespace acido_controls {
inline const auto resonance = makeCurve<32>([](double u,double){
    int i=int(u*31+.5);
    if(i<=21){const double c[]={0.89671995036, 0.083919942736, -0.021932861867, -0.0037184171421, -0.00076613104294, -0.00020154221043, -2.0946335202e-05};double y=evalSeries(c,(2*i-21.)/21.);return y;}
    if(i<=31){const double c[]={0.92231126095, -0.0042646010224, 0.033128685542, 0.010802064088, -0.0031750299612, -0.0019708246868, 0.00053508927465, 0.00063336029967};double y=evalSeries(c,(2*i-53.)/9.);return y;}
    return 0.9580000043;
});
}}


#include <algorithm>
#include <cmath>
namespace spirebridge {
// Acido kernel 0x33ed60, stage 0x3437c0, Spire 1.5.10.
// Independent DSP; control tables contain scalar coefficients, no sampled notes.
// Trigger/context reset remains external. Exact division replaces native rcpps+Newton.
class Acido {
 struct Stage {
  float o1=0,o2=0,o3=0,y4=0,i1=0,i2=0,i3=0,i4=0;
  float process(float x,float a,float b,float k,int mode){
   float u=x-k*y4;
   float v1=(i1+u)*a;v1=v1-o1*b;
   float v2=(i2+v1)*a;v2=v2-o2*b;
   float v3=(i3+v2)*a;v3=v3-o3*b;
   float v4=(i4+v3)*a;v4=v4-y4*b;
   float y=std::min(std::max(v4,-1.414f),1.414f);
   float t=y*y;t=t*-.16666667f;t=t*y;t=t+y;
   y4=t;i1=u;i2=v1;i3=v2;i4=v3;o1=v1;o2=v2;o3=v3;
   return mode==0?v1:mode==1?v2:mode==2?v3:t;
  }
 } stages[2];
 int mode_=0;float sr_=48000;bool valid_=false;
 static float curve(const float*t,int n,float p){p=std::min(std::max(p,0.f),1.f)*float(n-1);int i=int(p);if(i>n-2)i=n-2;float f=p-float(i);return t[i]+(t[i+1]-t[i])*f;}
 public:
 bool configure(int mode,float sr=48000){valid_=false;if(mode<0||mode>3||!std::isfinite(sr)||sr<32000||sr>192000)return false;mode_=mode;if(sr!=sr_)cachedCutBits_=0xffffffffu;sr_=sr;valid_=true;return true;}
 void reset(){for(auto&s:stages)s=Stage{};}
 uint32_t cachedCutBits_=0xffffffffu,cachedResBits_=0xffffffffu;float cA_=0,cB_=0,cK_=0,cG_=0; // coefficient cache keyed by exact input bits (NaN pattern = empty)
 void process(float*l,float*r,const float*cut,const float*res,int frames){
  if(!valid_||!l||!r||!cut||!res||frames<=0)return;
  for(int n=0;n<frames;n++){
   // Coefficients depend only on (cut,res,sample rate): reuse them while both inputs repeat exactly (same values).
   uint32_t cb,rb;std::memcpy(&cb,&cut[n],4);std::memcpy(&rb,&res[n],4);
   if(!(cb==cachedCutBits_&&rb==cachedResBits_)){
   float f=curve(perfecto_controls::frequency,120,cut[n]);if(sr_!=44100.f)f*=44100.f/sr_;
   float a=f*.8f;a=1.8f-a;a=a*f;float b=a+a;b=b+-1.f;
   float k=curve(acido_controls::resonance,32,cut[n]);k=k*res[n];k=k*.955f;
   float x=a*1.3862489f;x=1.3862489f-x;float num=x*x+12.f,den=num;float sx=x*6.f;num=num+sx;den=den-sx;k=(k*num)/den;
   float g=res[n]*-.3f;g=g+1.f;cachedCutBits_=cb;cachedResBits_=rb;cA_=a;cB_=b;cK_=k;cG_=g;}
   const float a=cA_,b=cB_,k=cK_,g=cG_;
   l[n]=stages[0].process(l[n],a,b,k,mode_)*g;
   r[n]=stages[1].process(r[n],a,b,k,mode_)*g;
  }
 }
};
}



// ---- scorpio.h ----

// ---- scorpio_controls.h ----

namespace spirebridge { namespace scorpio_controls {
inline const auto frequency=makeCurve<120>([](double u,double x){
 int i=int(u*119+.5);
 if(i==120)return 0.;
 if(i==119)return .738;
 double hz=std::exp2((i+(i>1?1:0))/12.);
 double w=.00077737*hz; return std::round(1e6*w*(1-w*w*(.04345+.0041*w*w)))/1e6;
});
inline const auto resonance = makeCurve<32>([](double u,double x){
 if(u==0)return 0.0;
 if(u==1)return 0.2714999914;
 const double a[]={0.179835039, 0.106068778, -0.0353891325, 0.0244663437, -0.00646553441, 0.00399388216, -0.00162738183, 0.000929511358, -0.000458298013, 0.000233512751, -0.00013263504, 5.43251493e-05};
 double b=0,c=0;
 for(int k=11;k>0;--k){double z=2*x*b-c+a[k]; c=b;b=z;}
 double y=x*b-c+a[0];
 return std::clamp(y,0.0,0.2714999914);
});
inline const auto gain01 = makeCurve<32>([](double u,double x){
 if(u==0)return 4.91809988;
 if(u==1)return 3.75999999;
 const double a[]={4.6192299, -0.916523527, -0.215349219, 0.338763707, -0.0692203722, 7.04026305e-05, 0.00404980986, -0.00132621788, 0.000182978343, 5.71768592e-05, 0.000119134729};
 double b=0,c=0;
 for(int k=10;k>0;--k){double z=2*x*b-c+a[k]; c=b;b=z;}
 double y=x*b-c+a[0];
 return std::clamp(y,3.748800039,5.609600067);
});
inline const auto gain2 = makeCurve<32>([](double u,double x){
 if(u==0)return 3.003700018;
 if(u==1)return 3.680999994;
 const double a[]={4.01042773, -0.0906348619, -0.596609619, 0.433475683, -0.0770794397, -0.00261574125, 0.00524952146, -0.00151239435, 0.00017608524, 4.07287056e-05, 0.000127674411};
 double b=0,c=0;
 for(int k=10;k>0;--k){double z=2*x*b-c+a[k]; c=b;b=z;}
 double y=x*b-c+a[0];
 return std::clamp(y,3.003700018,4.872200012);
});
inline const auto gain3 = makeCurve<32>([](double u,double x){
 if(u==0)return 4.358300209;
 if(u==1)return 3.680999994;
 const double a[]={4.24116054, -0.592234051, -0.174586135, 0.255688984, -0.0504769068, -0.0011104778, 0.00333636173, -0.000965568033, 7.4873188e-05, 4.24702226e-05, 0.000105484824};
 double b=0,c=0;
 for(int k=10;k>0;--k){double z=2*x*b-c+a[k]; c=b;b=z;}
 double y=x*b-c+a[0];
 return std::clamp(y,3.664599895,4.929200172);
});
inline const auto cutRes=makeCurve<128>([](double u,double x){return u==1?1.:u<.95?0.:.1245*std::exp(.88*(127*u-126));});
inline const auto driveRes = makeCurve<32>([](double u,double){
    int i=int(u*31+.5);
    if(i<=14){const double c[]={0.003796016463, 0.0050813360495, 0.0016439817063, 0.00041706347601, 6.0002018303e-05, 1.6011458505e-06};double y=evalSeries(c,(2*i-14.)/14.);return y;}
    if(i<=31){const double c[]={-2.4335978067, 2.0025168381, 0.22913900998, 0.11932778002, 0.051040572763, 0.022241218082, 0.0077570209778, 0.0019838460936, 0.00048148883603, -0.00088995988055};double y=evalSeries(c,(2*i-46.)/16.);return std::exp(y);}
    return 1.0;
});
inline const auto driveCut = makeCurve<32>([](double u,double){
    int i=int(u*31+.5);
    if(i<=18){const double c[]={0.93036590754, -0.10623753459, -0.04561351842, -0.011398408992, -0.0032846223047, -0.0010919978721, -0.00033618858912, -0.00017205623904, -3.1578531462e-05};double y=evalSeries(c,(2*i-18.)/18.);return y;}
    if(i<=31){const double c[]={0.33443885531, -0.26781964331, 0.10169409559, -0.014124529902, -0.0091864904049, 0.0091277042822, -0.0036557739167, -0.00047861797444, 0.0013093028892, -0.0013048972995};double y=evalSeries(c,(2*i-50.)/12.);return y;}
    return 0.150000006;
});
inline const auto shape=makeCurve<20>([](double u,double x){
    double v=std::abs(x)*9.5;
    if(v<=3.5)return std::round(x*95000/7)*.0001;
    double t=(v-3.5)/6;
    return std::copysign(.5+t*(.976-t*(.401+.075*t)),x);
});
}}


#include <algorithm>
#include <cmath>
namespace spirebridge {
// Scorpio 0x3407a0 / 0x342b20. Four substeps, nonlinear feedback, optional pole cascade.
// No original library dependency; trigger/context reset is supplied externally.
class Scorpio {
 struct Channel {float a=0,b=0,c=0,d=0,e=0,f=0,g=0,h=0;} state_[2];
 int mode_=0;float sr_=48000;bool valid_=false;
 static float curve(const float*t,int n,float v){float p=std::clamp(v,0.f,1.f)*float(n-1);int i=int(p),j=i==n-1?0:i+1;float f=p-float(i);return t[i]+(t[j]-t[i])*f;}
 static float pair(float x,float coeff,float k,float&a,float&b,bool cubic){float v=(a-b)*k;float u=x-a;
  if(cubic){v=std::clamp(v,-1.414f,1.414f);float t=-.16666667f*v;u=u+v;t=t*(v*v);u=u+t;}else{v=std::max(v,-1.f);u=u+v;}
  u=u*coeff;a=u+a;b=(a-b)*coeff+b;return b;}
 static void four(float x,float coeff,float k,float&a,float&b,float&c,float&d,bool cubic,bool cascade,float*out){
  for(int i=0;i<4;i++){float y=pair(x,coeff,k,a,b,cubic);if(cascade){c=(y-c)*coeff+c;d=(c-d)*coeff+d;y=d;}out[i]=y;}}
 float sample(Channel&s,float input,float coeff,float k,float drive,float k2){
  float o[4],x=input;
  if(mode_==0||mode_==1){x=x*1.2f;x=x*drive;four(x,coeff,k,s.a,s.b,s.c,s.d,true,mode_==1,o);float base[4],delta[4];for(int i=0;i<4;i++){float p=o[i]*.8f;p=p+.5f;p=std::clamp(p,0.f,1.f);p=p*19.f;int j=int(p),next=j==19?0:j+1;base[i]=scorpio_controls::shape[j];delta[i]=(scorpio_controls::shape[next]-base[i])*(p-float(j));}float sum=base[3]+base[2];sum=sum+base[1];sum=sum+base[0];float d1=delta[0]+delta[2],d2=delta[1]+delta[3];sum=sum+(d1+d2);return sum*.095f;}
  if(mode_==2){four(x,coeff,k,s.a,s.b,s.c,s.d,false,false,o);float sum=o[0]+o[1];sum=sum+o[2];sum=sum+o[3];return sum*.25f;}
  x=x*1.2f;four(x,coeff,mode_==5?k2:k,s.a,s.b,s.c,s.d,false,true,o);
  if(mode_==3){float sum=o[0]+o[1];sum=sum+o[2];sum=sum+o[3];return sum*.21f;}
  float z[4];for(int i=0;i<4;i++)z[i]=input+o[i]*-.83f;
  float sum=z[3]+z[1];float sum2=z[2]+z[0];sum=sum2+sum;
  if(mode_==4)return sum*.23f;
  float mid=sum*.252f;four(mid,coeff,k,s.e,s.f,s.g,s.h,false,true,o);sum=o[0]+o[1];sum=sum+o[2];sum=sum+o[3];return sum*.21f;
 }
 public:
 bool configure(int mode,float sr=48000){valid_=false;if(mode<0||mode>5||!std::isfinite(sr)||sr<32000||sr>192000)return false;if(mode!=mode_)reset();mode_=mode;sr_=sr;valid_=true;return true;}
 void reset(){for(auto&s:state_)s=Channel{};}
 void process(float*l,float*r,const float*cut,const float*res,int frames){if(!valid_||!l||!r||!cut||!res||frames<=0)return;using namespace scorpio_controls;
  for(int n=0;n<frames;n++){
   float c=std::clamp(cut[n],0.f,1.f),q=std::clamp(res[n],0.f,1.f);
   float coeff=curve(frequency,120,c);coeff=coeff*44100.f;coeff=coeff/sr_;
   float effective=q,k,k2=0;
   if(mode_==4){float cr=curve(cutRes,128,c);float a=(1.f-cr)*q;effective=float(double(a)+double(cr)*.62);}
   if(mode_==5){float cr=curve(cutRes,128,c);float rp=cr*19.219999f;int ri=int(rp),rj=ri==31?0:ri+1;float rt=resonance[ri]+(resonance[rj]-resonance[ri])*(rp-float(ri));float gain=curve(gain3,32,c);float t=gain*.62f;t=t+-2.2822201f;t=t*cr;t=t+3.681f;t=t*rt;k2=float(double(t)/(1.-double(coeff))+double(t));}
   float rt=curve(resonance,32,effective);
   const float*gt=mode_<2?gain01:mode_==2?gain2:gain3;float pos=c*31.f;int gi=int(pos),gj=gi==31?0:gi+1;float gainBase=gt[gi],gainDelta=(gt[gj]-gainBase)*(pos-float(gi));
   float base=mode_<2?3.76f:3.681f;
   if(mode_==5){k=gainBase+gainDelta;k=k-base;}else{k=gainBase-base;k=k+gainDelta;}k=k*effective;k=k+base;k=k*rt;
   k=float(double(k)/(1.-double(coeff))+double(k));
   float dr=curve(driveRes,32,q);float drive=curve(driveCut,32,c)*dr;drive=drive+(1.f-dr);
   l[n]=sample(state_[0],l[n],coeff,k,drive,k2);r[n]=sample(state_[1],r[n],coeff,k,drive,k2);
  }
 }
};
}



// ---- combo.h ----

#include <vector>
#include <algorithm>
#include <cmath>
namespace spirebridge {
// Combo filter, native 0x341000: two 38400-sample feedback delay rings, cutoff-controlled
// fractional taps. Mode selects feedback polarity and a small stereo cutoff offset.
// Ring allocation happens in the constructor off RT; configure preserves delay history/cursors.
// Native mode>3 branch uses .95 feedback and zero stereo offset (measured modes4/5).
class Combo {
 std::vector<float> ring_[2];int cursor_[2]{};int mode_=0;float rate_=48000;bool valid_=false;
 static constexpr int size_=38400;
 static float negativeDelay(float cutoff,float offset,float scale){
  float x=1.f-cutoff;x=x+offset;float u=x*119.f;int i=int(u),j=i>=119?0:i+1;
  float d=(float(i)-u)*(scorpio_controls::frequency[j]-scorpio_controls::frequency[i]);d=d-scorpio_controls::frequency[i];return d*scale;
 }
 float tap(int ch,float delay)const{
  double p=double(cursor_[ch])+double(delay);if(p<0)p+=38400.;int i=int(p),j=i>38398?0:i+1;
  float a=ring_[ch][i],b=ring_[ch][j];float f=float(p)-float(i);return a+(b-a)*f;
 }
 public:
 Combo(){for(auto&r:ring_)r.resize(size_,0.f);}
 bool configure(int mode,float sampleRate=48000){valid_=false;if(mode<0||mode>5||!std::isfinite(sampleRate)||sampleRate<32000||sampleRate>192000)return false;
  mode_=mode;rate_=sampleRate;valid_=true;return true;}
 void reset(){for(auto&r:ring_)std::fill(r.begin(),r.end(),0.f);cursor_[0]=cursor_[1]=0;}
 void process(float*l,float*r,const float*cutoff,const float*resonance,int frames,const int*triggers=nullptr){if(!valid_||!l||!r||!cutoff||!resonance||frames<=0)return;
  float scale=rate_*.125f,polarity=mode_>3?.95f:(mode_%2?-.99f:.99f),offset=mode_>=2&&mode_<=3?.005f:0.f;
  for(int n=0;n<frames;n++){
   if(triggers&&triggers[n]==1&&resonance[n]<.2f)for(auto&ring:ring_)std::fill(ring.begin(),ring.end(),0.f); // native keeps cursors on this clear
   float a=tap(0,negativeDelay(cutoff[n],0,scale)),b=tap(1,negativeDelay(cutoff[n],offset,scale));
   float oneMinus=1.f-resonance[n];oneMinus=oneMinus*oneMinus;float gain=1.f-oneMinus;gain=gain*polarity;
   ring_[0][cursor_[0]]=a*gain+l[n];ring_[1][cursor_[1]]=gain*b+r[n];
   if(++cursor_[0]==size_)cursor_[0]=0;if(++cursor_[1]==size_)cursor_[1]=0;
   float il=l[n]*.38f,ir=r[n]*.38f;l[n]=il+a*.62f;r[n]=ir+b*.62f;
  }
 }
};
}



// ---- distortion_filter.h ----

#include <algorithm>
#include <cmath>
namespace spirebridge {
// Filter family6 "Shaper", kernel0x3413e0 (distinct from the global Shaper effect).
// Four repeated input steps -> FIR16 -> Saturate/Foldback -> sum*.0425 -> cutoff-controlled tone band (Resonance drives the nonlinear gain).
class DistortionFilter {
 inline static constexpr float coeff_[16]={.000662391249f,.00325852074f,.0111736711f,.0276015382f,.0524559468f,.0815168172f,.107538275f,.122949898f,.122949898f,.107538275f,.0815168172f,.0524559468f,.0276015382f,.0111736711f,.00325852074f,.000662391249f};
 // Mirrored circular storage makes the sixteen history reads contiguous.
 // FIR multiply/add order stays native; no reassociation or grouped coefficients.
 float ring_[2][32]{},low_[2]{},band_[2]{};int cursor_=0,mode_=0;float sr_=48000;bool valid_=false;
 static float curve(const float*t,int last,float u){int i=int(u),j=i>=last?0:i+1;return t[i]+(t[j]-t[i])*(u-std::floor(u));}
 float shape(float x,int step)const{if(mode_==1){if(x>0)return std::sin(float(double(x)*3.846));return std::max(x,-1.f);}
  x=std::clamp(x,-1.f,1.f);float square=x*x;float v;if(step==0){v=square*.33333334f;v=v*x;}else{v=.33333334f*x;v=v*square;}v=x-v;return v*1.5f;}
 void tone(float&l,float&r,float q){float inv=1.f/sr_,a,b;if(q>.5f){float pos=q*238.f;pos=pos+-119.f;float hz=curve(fxSemitoneHz,119,pos);float index=inv*1023.f;index=index*hz;b=curve(fxOnePoleCoef,1023,index);a=curve(fxOnePoleCoef,1023,inv*20460000.f);}else{float hz=curve(fxSemitoneHz,119,q*238.f);float index=inv*1023.f;index=index*hz;a=curve(fxOnePoleCoef,1023,index);b=curve(fxOnePoleCoef,1023,inv*20460.f);}
  float*io[2]={&l,&r};for(int ch=0;ch<2;ch++){float x=*io[ch];float v=(x-low_[ch])*b;v=v+low_[ch];low_[ch]=v;v=v+band_[ch];v=x-v;v=v*a;v=v+band_[ch];band_[ch]=v;*io[ch]=v;}}
 public:
 bool configure(int mode,float sampleRate=48000){valid_=false;if(mode<0||mode>1||!std::isfinite(sampleRate)||sampleRate<32000||sampleRate>192000)return false;mode_=mode;sr_=sampleRate;valid_=true;return true;}
 void reset(){for(auto&r:ring_)for(auto&v:r)v=0;for(int i=0;i<2;i++)low_[i]=band_[i]=0;cursor_=0;}
 void process(float*l,float*r,const float*cutoff,const float*resonance,int frames){if(!valid_||!l||!r||!cutoff||!resonance||frames<=0)return;
  for(int n=0;n<frames;n++){float gain=resonance[n]*(mode_==0?40.f:20.f);gain=gain+5.f;float input[2]={l[n]*gain,r[n]*gain},sum[2]{};
   for(int step=0;step<4;step++){ring_[0][cursor_]=ring_[0][cursor_+16]=input[0];ring_[1][cursor_]=ring_[1][cursor_+16]=input[1];const float*left=ring_[0]+cursor_+16;const float*right=ring_[1]+cursor_+16;float filtered[2]={left[0]*coeff_[0],right[0]*coeff_[0]};
    for(int i=1;i<16;i++){filtered[0]=left[-i]*coeff_[i]+filtered[0];filtered[1]=right[-i]*coeff_[i]+filtered[1];}
    if(++cursor_==16)cursor_=0;sum[0]=shape(filtered[0],step)+sum[0];sum[1]=shape(filtered[1],step)+sum[1];}
   l[n]=sum[0]*.0425f;r[n]=sum[1]*.0425f;tone(l[n],r[n],cutoff[n]);}
 }
};
}



namespace spirebridge {
struct RoutedFilter {int type=0,mode=0;float cutoff=.5f,resonance=0;};
// Two filter inputs, serial (0) / parallel (1), and linear output balance.
// Scope: Bypass (0), Perfecto (1), Acido (2), Infecto (3), Scorpio (4), Combo (5), Shaper (6, Saturate/Foldback). Link, key tracking and modulation are external.
class FilterRouting {
 Infecto filters[2];Perfecto perfecto[2];Acido acido[2];Scorpio scorpio[2];Combo combo[2];DistortionFilter distortion[2];RoutedFilter settings[2];int route=0;float balance=.5f,rate=48000;bool valid=false;float secondOutput_[2][256]{};int blockFrames_=0;
 public:
 bool configure(const RoutedFilter&first,const RoutedFilter&second,int routing,float outputBalance,float sr=48000){valid=false;if((routing!=0&&routing!=1)||!std::isfinite(outputBalance)||outputBalance<0||outputBalance>1)return false;
  RoutedFilter values[2]={first,second};
  // Native scheduler33af15 gates BOTH filters using the first mode unless type4.
  if(first.type!=4&&first.mode>=4){values[0].type=0;values[1].type=0;}for(int i=0;i<2;i++){if(values[i].type!=0&&values[i].type!=1&&values[i].type!=2&&values[i].type!=3&&values[i].type!=4&&values[i].type!=5&&values[i].type!=6)return false;if(values[i].type==1&&(values[i].mode<0||values[i].mode>5||!(values[i].cutoff>=0&&values[i].cutoff<=1)||!(values[i].resonance>=0&&values[i].resonance<=1)||(values[i].mode<4&&!perfecto[i].configure(values[i].mode,sr))))return false;if(values[i].type==2&&(!(values[i].cutoff>=0&&values[i].cutoff<=1)||!(values[i].resonance>=0&&values[i].resonance<=1)||(values[i].mode<0||values[i].mode>5||(values[i].mode<4&&!acido[i].configure(values[i].mode,sr)))))return false;if(values[i].type==4&&(!(values[i].cutoff>=0&&values[i].cutoff<=1)||!(values[i].resonance>=0&&values[i].resonance<=1)||!scorpio[i].configure(values[i].mode,sr)))return false;if(values[i].type==5&&(!(values[i].cutoff>=0&&values[i].cutoff<=1)||!(values[i].resonance>=0&&values[i].resonance<=1)||!combo[i].configure(values[i].mode,sr)))return false;if(values[i].type==6&&(!(values[i].cutoff>=0&&values[i].cutoff<=1)||!(values[i].resonance>=0&&values[i].resonance<=1)||!distortion[i].configure(values[i].mode,sr)))return false;if(!filters[i].configure(values[i].cutoff,values[i].resonance,values[i].type==3?values[i].mode:0,sr))return false;settings[i]=values[i];}
  route=routing;balance=outputBalance;rate=sr;valid=true;return true;
 }
 void reset(){for(auto&c:secondOutput_)std::fill_n(c,256,0.f);blockFrames_=0;for(auto&f:filters)f.reset();for(auto&p:perfecto)p.reset();for(auto&a:acido)a.reset();for(auto&s:scorpio)s.reset();for(auto&c:combo)c.reset();for(auto&d:distortion)d.reset();}
 // Native second output buffers survive callbacks and are scaled by balance in place.
 // Dispatcher clears the larger old/new span when callback length changes (0x339dad).
 void beginBlock(int frames){if(frames<1||frames>256)return;if(frames!=blockFrames_){const int n=(std::max(frames,blockFrames_)+3)&~3;for(auto&c:secondOutput_)std::fill_n(c,n,0.f);blockFrames_=frames;}}
 void recordSecondOutput(int index,float l,float r){if(index>=0&&index<256){secondOutput_[0][index]=l;secondOutput_[1][index]=r;}}
 // Per-sample smoothed output balance (native flt_balance smoother); ignored when invalid.
 void setBalance(float value){if(std::isfinite(value)&&value>=0&&value<=1)balance=value;}
 bool bothBypassed()const{return valid&&settings[0].type==0&&settings[1].type==0;}int routeValue()const{return route;}float balanceValue()const{return balance;}
 // Per-sample smoothed cutoff/resonance: native Infecto kernel derives coefficients per sample from
 // the smoother buffer (+matrix vector). Keeps filter state; ignored for Bypass or invalid values.
 void setControls(int index,float cutoff,float resonance){if(!valid||index<0||index>1)return;
  if(settings[index].type==1||settings[index].type==2||settings[index].type==4||settings[index].type==5||settings[index].type==6){if(std::isfinite(cutoff)&&std::isfinite(resonance)&&cutoff>=0&&cutoff<=1&&resonance>=0&&resonance<=1){settings[index].cutoff=cutoff;settings[index].resonance=resonance;}return;}
  if(settings[index].type!=3)return;
  if(filters[index].configure(cutoff,resonance,settings[index].mode,rate)){settings[index].cutoff=cutoff;settings[index].resonance=resonance;}
  else filters[index].configure(settings[index].cutoff,settings[index].resonance,settings[index].mode,rate);}
 SPIREBRIDGE_FORCE_INLINE void process(const FilterBuses&b,float&l,float&r,int trigger=0,bool zeroOrigin=false,int bufferIndex=0){if(!valid){l=r=0;return;}float a=b.left1,c=b.right1,d=b.left2,e=b.right2;
  // Both filters bypassed: only routing and balance (same operations as below).
  if(settings[0].type==0&&settings[1].type==0){if(route==0){d=a+d;e=c+e;}a=(1-balance)*a;c=(1-balance)*c;d*=balance;e*=balance;recordSecondOutput(bufferIndex,d,e);l=d+a;r=e+c;return;}
  if(trigger==1&&zeroOrigin)for(int i=0;i<2;i++){if(settings[i].type==1&&settings[i].mode<4)perfecto[i].reset();if(settings[i].type==2&&settings[i].mode<4)acido[i].reset();if(settings[i].type==3)filters[i].reset();if(settings[i].type==4)scorpio[i].reset();}
  if(settings[0].type==3)filters[0].process(a,c);else if(settings[0].type==1)perfecto[0].process(&a,&c,&settings[0].cutoff,&settings[0].resonance,1);
  if(settings[0].type==2)acido[0].process(&a,&c,&settings[0].cutoff,&settings[0].resonance,1);
  if(settings[0].type==4)scorpio[0].process(&a,&c,&settings[0].cutoff,&settings[0].resonance,1);
  if(settings[0].type==5)combo[0].process(&a,&c,&settings[0].cutoff,&settings[0].resonance,1,&trigger);
  if(settings[0].type==6)distortion[0].process(&a,&c,&settings[0].cutoff,&settings[0].resonance,1);
  if(route==0){d=a+d;e=c+e;}
  if(settings[1].type==3)filters[1].process(d,e);else if(settings[1].type==1&&settings[1].mode<4)perfecto[1].process(&d,&e,&settings[1].cutoff,&settings[1].resonance,1);
  if(settings[1].type==2&&settings[1].mode<4)acido[1].process(&d,&e,&settings[1].cutoff,&settings[1].resonance,1);
  if(settings[1].type==4)scorpio[1].process(&d,&e,&settings[1].cutoff,&settings[1].resonance,1);
  if(settings[1].type==5)combo[1].process(&d,&e,&settings[1].cutoff,&settings[1].resonance,1,&trigger);
  if(settings[1].type==6)distortion[1].process(&d,&e,&settings[1].cutoff,&settings[1].resonance,1);
  if((settings[1].type==1||settings[1].type==2)&&settings[1].mode>=4){const int k=bufferIndex>=0&&bufferIndex<256?bufferIndex:0;d=secondOutput_[0][k];e=secondOutput_[1][k];if(settings[1].type==2){float gain=settings[1].resonance*-.3f;gain=gain+1.f;d*=gain;e*=gain;}}
  a=(1-balance)*a;c=(1-balance)*c;d*=balance;e*=balance;recordSecondOutput(bufferIndex,d,e);l=d+a;r=e+c;
 }
};
}



// ---- master_output.h ----

#if defined(__SSE2__)
#include <emmintrin.h>
#endif
#include <algorithm>
#include <cmath>
namespace spirebridge {
// Native output transfer curve, scalar amplitude mapping, not recorded audio.
// Volume -> fixed 0.2 attenuation -> always-active transfer curve -> optional Boost.
// Warm and Soft EQ compensation are separate processing stages.
class MasterOutput {
 inline static constexpr float curve[21]={-1,-.9826f,-.941f,-.8727f,-.7758f,-.6504f,-.5f,-.3571f,-.2143f,-.0714f,.0714f,.2143f,.3571f,.5f,.6504f,.7758f,.8727f,.941f,.9826f,1,0};
 float volume=0;bool boost=false,valid=false;
 float channel(float x)const{if(!valid||!std::isfinite(x))return 0;x*=volume;x*=.2f;x+=.5f;float p=std::clamp(x,0.f,1.f)*19;int i=int(p);float y=curve[i]+(curve[i+1]-curve[i])*(p-i);return boost?y+y:y;}
 public:
 bool configure(float v,bool b=false){valid=false;if(!std::isfinite(v)||v<0||v>1)return false;volume=v;boost=b;valid=true;return true;}
 // Per-sample smoothed volume (native volume smoother, node22); ignored when invalid.
 void setVolume(float v){if(std::isfinite(v)&&v>=0&&v<=1)volume=v;}
 void process(float&l,float&r)const{l=channel(l);r=channel(r);}
 // Block form of setVolume(volume[i]) + process(l[i],r[i]); identical per-sample arithmetic (curve slopes are the same
 // differences channel() forms), four samples per SSE2 step.
 void processBlock(float*l,float*r,const float*vol,int n){
  if(!valid){for(int i=0;i<n;i++)l[i]=r[i]=0;return;}
  int i=0;
#if defined(__SSE2__)
  alignas(16) float v[256];
  if(n<=256){for(int k=0;k<n;k++){if(vol)setVolume(vol[k]);v[k]=volume;}
   static constexpr float slope[20]={curve[1]-curve[0],curve[2]-curve[1],curve[3]-curve[2],curve[4]-curve[3],curve[5]-curve[4],curve[6]-curve[5],curve[7]-curve[6],curve[8]-curve[7],curve[9]-curve[8],curve[10]-curve[9],curve[11]-curve[10],curve[12]-curve[11],curve[13]-curve[12],curve[14]-curve[13],curve[15]-curve[14],curve[16]-curve[15],curve[17]-curve[16],curve[18]-curve[17],curve[19]-curve[18],curve[20]-curve[19]};
   const __m128 zero=_mm_setzero_ps(),one=_mm_set1_ps(1.f),fifth=_mm_set1_ps(.2f),half=_mm_set1_ps(.5f),k19=_mm_set1_ps(19.f);
   auto run=[&](float*x){for(int k=0;k+4<=n;k+=4){__m128 a=_mm_loadu_ps(x+k);const __m128 finite=_mm_cmpeq_ps(_mm_sub_ps(a,a),zero);
     a=_mm_mul_ps(a,_mm_load_ps(v+k));a=_mm_mul_ps(a,fifth);a=_mm_add_ps(a,half);
     const __m128 p=_mm_mul_ps(_mm_min_ps(_mm_max_ps(a,zero),one),k19);const __m128i idx=_mm_cvttps_epi32(p);alignas(16) int id[4];_mm_store_si128((__m128i*)id,idx);
     const __m128 c=_mm_set_ps(curve[id[3]],curve[id[2]],curve[id[1]],curve[id[0]]),sl=_mm_set_ps(slope[id[3]],slope[id[2]],slope[id[1]],slope[id[0]]);
     __m128 y=_mm_add_ps(c,_mm_mul_ps(sl,_mm_sub_ps(p,_mm_cvtepi32_ps(idx))));if(boost)y=_mm_add_ps(y,y);
     _mm_storeu_ps(x+k,_mm_and_ps(finite,y));}};
   run(l);run(r);i=n&~3;
   for(;i<n;i++){const float saved=volume;volume=v[i];l[i]=channel(l[i]);r[i]=channel(r[i]);volume=saved;}
   return;}
#endif
  for(;i<n;i++){if(vol)setVolume(vol[i]);process(l[i],r[i]);}
 }
};
}



// ---- oscillator_tuning.h ----

#include <algorithm>
#include <cmath>
namespace spirebridge {
// Native common OSC KEYoff input: literal float bits0x3ec1830e, not exact48/127.
inline float oscillatorPitchInput(float keyboardPitch,bool keyFollow){return keyFollow?keyboardPitch:.377953f;}
// Common knob-to-semitone mapping; fine curve contains scalar control values only.
inline bool oscillatorTuning(float octave,float note,float fine,float&semitones){
 for(float v:{octave,note,fine})if(!std::isfinite(v)||v<0||v>1)return false;
 static constexpr float curve[32]={-.99f,-.7222f,-.576f,-.4733f,-.3936f,-.3298f,-.2774f,-.2327f,-.1941f,-.1602f,-.1301f,-.1029f,-.0779f,-.0545f,-.0323f,-.0107f,.0107f,.0323f,.0545f,.0779f,.1029f,.1301f,.1602f,.1941f,.2327f,.2774f,.3298f,.3936f,.4733f,.576f,.7222f,.99f};
 int oct=int(octave*8.99f)-4,coarse=int(note*22.99f)-11;float p=fine*31;int i=int(p),next=i<31?i+1:0;float delta=(curve[next]-curve[i])*(p-i);
 semitones=(float(oct*12+coarse)+curve[i])+delta;return true;
}
}



// ---- parameter_smoother.h ----

#include <cmath>
namespace spirebridge {
// Native shared one-pole parameter smoother (Spire 1.5.10, 0x2ddee0; used for OSC CtrlA/CtrlB/WT mix
// and others). c=sinf(pi*fc/sr); per sample y=(target-y)*c+y; after a block, |target-y|<.001 snaps
// y=target, fc=24 and state settles. setTarget: |target-y|>=.5 selects fc=240, else fc is kept.
// States: 0 idle (buffer constant), 1 ramping, 2 settled (next block fills constant, then idle).
// Constructed off the audio thread; process() is allocation-free. Buffer size limit 256 frames.
class ParameterSmoother {
 float sr_=48000,fc_=24,target_=0,y_=0,c_=0;int state_=0,frames_=-1;float buffer_[256]{};
 void coefficient(){float x=fc_*3.14159274f;c_=std::sin(x/sr_);}
 public:
 ParameterSmoother(){coefficient();}
 void reset(float value,float sampleRate,float initialCutoff=24){sr_=sampleRate;fc_=initialCutoff;target_=y_=value;state_=0;frames_=-1;coefficient();for(auto&b:buffer_)b=value;}
 void setTarget(float value){if(std::fabs(value-y_)>=.5f){fc_=240;coefficient();}target_=value;state_=1;}
 // Returns the per-sample buffer for this block (valid until the next call).
 const float* process(int frames,float sampleRate){if(frames<0||frames>256)return buffer_;
  bool changed=frames_!=frames;frames_=frames;
  if(changed&&state_==0)state_=2;
  if(state_==0)return buffer_;
  if(state_==2){for(int i=0;i<frames;i++)buffer_[i]=y_;state_=0;return buffer_;}
  if(sampleRate!=sr_){sr_=sampleRate;coefficient();}
  for(int i=0;i<frames;i++){float d=target_-y_;d=d*c_;y_=d+y_;buffer_[i]=y_;}
  if(std::fabs(target_-y_)<.001f){y_=target_;state_=2;fc_=24;c_=std::sin(75.398224f/sr_);}
  return buffer_;}
 float value()const{return y_;}float target()const{return target_;}float cutoff()const{return fc_;}int state()const{return state_;}
};
}



// ---- prepared_matrix.h ----

// ---- modulation_scalar.h ----

// ---- modulation_amount.h ----

#include <cmath>
#include <algorithm>
namespace spirebridge {
// Normalized knob -> signed modulation depth. Curves depend on the destination type.
// Does not implement source multiplication, nested depth modulation or MIDI modifiers.
inline constexpr float modulation_normal[32]={-1.0f,-0.729499996f,-0.581799984f,-0.478100002f,-0.397599995f,-0.333200008f,-0.280200005f,-0.235100001f,-0.196099997f,-0.161899999f,-0.131400004f,-0.1039f,-0.0786999986f,-0.0551000014f,-0.0326000005f,-0.0108000003f,0.0108000003f,0.0326000005f,0.0551000014f,0.0786999986f,0.1039f,0.131400004f,0.161899999f,0.196099997f,0.235100001f,0.280200005f,0.333200008f,0.397599995f,0.478100002f,0.581799984f,0.729499996f,1.0f};
inline constexpr float modulation_pitch[32]={-1.0f,-0.843500018f,-0.683799982f,-0.522899985f,-0.366299987f,-0.227799997f,-0.125799999f,-0.0648000017f,-0.0329000019f,-0.0167999994f,-0.00879999995f,-0.00490000006f,-0.00300000003f,-0.00190000003f,-0.00100000005f,0.0f,0.0f,0.00100000005f,0.00190000003f,0.00300000003f,0.00490000006f,0.00879999995f,0.0167999994f,0.0329000019f,0.0648000017f,0.125799999f,0.227799997f,0.366299987f,0.522899985f,0.683799982f,0.843500018f,1.0f};
inline constexpr float modulation_cutoff[32]={-1.0f,-0.875500023f,-0.776799977f,-0.690699995f,-0.612800002f,-0.540700018f,-0.473199993f,-0.40959999f,-0.349299997f,-0.291900009f,-0.237200007f,-0.185100004f,-0.135299996f,-0.0878999978f,-0.0427000001f,0.0f,0.0f,0.0427000001f,0.0878999978f,0.135299996f,0.185100004f,0.237200007f,0.291900009f,0.349299997f,0.40959999f,0.473199993f,0.540700018f,0.612800002f,0.690699995f,0.776799977f,0.875500023f,1.0f};
inline float modulationAmountSigned(float signedAmount,int type){
 if(!std::isfinite(signedAmount)||type<0||type>5)return 0;signedAmount=std::clamp(signedAmount,-1.f,1.f);
 if(type>=3)return signedAmount*(type==3?1.f:(type==4?2.f:4.f));
 const float*curve=type==0?modulation_normal:(type==1?modulation_pitch:modulation_cutoff);
 // Mirror the signed intermediate and map back, including its float rounding.
 float p=(signedAmount*.5f+.5f)*31;int i=std::min(30,int(p));return curve[i]+(curve[i+1]-curve[i])*(p-i);
}
inline float modulationAmount(float normalized,int type){if(!std::isfinite(normalized))return 0;return modulationAmountSigned(std::clamp(normalized,0.f,1.f)*2-1,type);}
}


#include <array>
#include <cstdint>
namespace spirebridge {
struct MatrixDepthMod {float amount=0,velocity=0;int source1=-1,source2=-1;};
struct MatrixRoute {int source=0;float amount=0,velocity=0;const MatrixDepthMod*depth=nullptr;int depthCount=0;};
// Depth views can be absent while the same main source aliases a global provider.
struct MatrixSources {std::array<const float*,32> channel{};const float*velocity=nullptr;const float*inverseVelocity=nullptr;int frames=0;uint32_t absentDepthSources=0;std::array<const bool*,4> exceptionalLfo{};};
// Exceptional provenance follows the same main/depth source presence as vector arithmetic.
// Currently emitted by Triangle LFO only; numeric channels themselves remain finite.
inline bool modulationExceptionalAt(const MatrixRoute*routes,int count,const MatrixSources&s,int frame,uint32_t absentDepth=0){
 if(frame<0||frame>=s.frames||!routes)return false;absentDepth|=s.absentDepthSources;
 auto exceptional=[&](int source,bool depth){return source>=8&&source<12&&s.channel[source]&&
   (!depth||!(absentDepth&(uint32_t(1)<<source)))&&s.exceptionalLfo[source-8]&&s.exceptionalLfo[source-8][frame];};
 for(int i=0;i<count;i++){const auto&r=routes[i];if(r.source<0||r.source>=32||!s.channel[r.source])continue;
  if(exceptional(r.source,false))return true;
  for(int j=0;j<r.depthCount;j++)if(exceptional(r.depth[j].source1,true)||exceptional(r.depth[j].source2,true))return true;
 }return false;
}
// Native scalar control-rate rule. This is not the per-sample/vector matrix,
// source lifecycle, route compiler, smoothing, or a MIDI voice manager.
// Wave selection inline345a20 uses maximum endpoints; other scalar targets use mean.
inline bool evaluateModulationScalar(float base,int type,const MatrixRoute*routes,int count,const MatrixSources&s,float&out,bool maximumEndpoints=false,const float* depthSamples=nullptr){
 out=0;if(!std::isfinite(base)||base<0||base>1||type<0||type>5||count<0||count>32||(count&&!routes)||s.frames<1)return false;
 // Native scalar354de0 bypasses the entire matrix for a one-sample block.
 if(s.frames==1){out=base;return true;}
 auto signedControl=[](float x){return std::isfinite(x)&&x>=-1&&x<=1;};
 auto value=[&](int source,int frame,float&v){if(source<0||source>=32)return false;if(!s.channel[source]){v=0;return true;}v=s.channel[source][frame];return std::isfinite(v);};
 auto velocityFactor=[&](float knob,float&v){v=1;if(knob>0){if(!s.velocity)return false;float x=s.velocity[s.frames-2];if(!std::isfinite(x))return false;v=(1.f-knob)+knob*x;}else if(knob<0){if(!s.inverseVelocity)return false;float x=s.inverseVelocity[s.frames-2];if(!std::isfinite(x))return false;v=(knob+1.f)-knob*x;}return true;};
 bool exceptional=false;
 auto sourceExceptional=[&](int source,int frame){return source>=8&&source<12&&s.channel[source]&&s.exceptionalLfo[source-8]&&s.exceptionalLfo[source-8][frame];};
 float sum=0;
 for(int i=0;i<count;i++){const auto&r=routes[i];if(r.source<0||r.source>=32||!signedControl(r.amount)||!signedControl(r.velocity)||r.depthCount<0||r.depthCount>32||(r.depthCount&&!r.depth))return false;
  if(!s.channel[r.source])continue;
  float first,last;if(!value(r.source,0,first)||!value(r.source,s.frames-1,last))return false;float mean=maximumEndpoints?std::max(first,last):(last+first)*.5f;
  if(maximumEndpoints){
   // Native MAXSS(first,last) returns its right operand when either is unordered.
   // An exceptional first endpoint is discarded; an exceptional last one propagates.
   if(sourceExceptional(r.source,s.frames-1))exceptional=true;
   else if(sourceExceptional(r.source,0))mean=last;
  }else exceptional|=sourceExceptional(r.source,0)||sourceExceptional(r.source,s.frames-1);
  float amount=modulationAmountSigned(r.amount,type);
  for(int j=0;j<r.depthCount;j++){const auto&d=r.depth[j];if(!signedControl(d.amount)||!signedControl(d.velocity)||d.source1< -1||d.source1>=32||d.source2< -1||d.source2>=32)return false;
   // The nested-depth path has a different float operation order from the main curve.
   float p=d.amount*15.5f+15.5f;int index=int(p),next=index<31?index+1:0;float fraction=p-float(index);
   float depth=modulation_normal[index]+(modulation_normal[next]-modulation_normal[index])*fraction;
   if(d.source1>=0&&!(s.absentDepthSources&(uint32_t(1)<<d.source1)))exceptional|=sourceExceptional(d.source1,s.frames-2);
   if(d.source2>=0&&!(s.absentDepthSources&(uint32_t(1)<<d.source2)))exceptional|=sourceExceptional(d.source2,s.frames-2);
   float source;if(d.source1>=0){if(s.absentDepthSources&(uint32_t(1)<<d.source1)){source=0;}else if(depthSamples){source=depthSamples[d.source1];if(!std::isfinite(source))return false;}else if(!value(d.source1,s.frames-2,source))return false;amount+=source*depth;}
   if(d.source2>=0){if(s.absentDepthSources&(uint32_t(1)<<d.source2)){source=0;}else if(depthSamples){source=depthSamples[d.source2];if(!std::isfinite(source))return false;}else if(!value(d.source2,s.frames-2,source))return false;amount+=depth*source;}
   float factor;if(!velocityFactor(d.velocity,factor))return false;if(d.velocity!=0)amount*=factor;
  }
  float factor;if(!velocityFactor(r.velocity,factor))return false;if(r.velocity!=0)amount*=factor;
  amount*=mean;sum+=amount;
 }
 float result=sum+base;if(!std::isfinite(result))return false;out=exceptional?0.f:std::clamp(result,0.f,1.f);return true;
}
}



// ---- parameter_ids.h ----

// Generated from schema/spire_1_5_10.json; do not hand-edit indices.
// Schema SHA256: 408cff420196ac321d38db5026db7185b7f38749cfee4b9348c0092b49235290
namespace spirebridge { namespace parameter {
enum Id : int {
 mode = 0,
 poly = 1,
 bend_up = 2,
 bend_dn = 3,
 glide_log = 4,
 glide = 5,
 drift = 6,
 x_comp = 7,
 velocity = 8,
 volume = 9,
 eq_band = 10,
 eq_power = 11,
 eq_low_frq = 12,
 eq_low_Q = 13,
 eq_low_lev = 14,
 eq_mid_frq = 15,
 eq_mid_Q = 16,
 eq_mid_lev = 17,
 eq_hi_frq = 18,
 eq_hi_Q = 19,
 eq_hi_lev = 20,
 mix_osc1 = 21,
 mix_osc2 = 22,
 mix_osc3 = 23,
 mix_osc4 = 24,
 osc1_type = 25,
 osc1_oct = 26,
 osc1_note = 27,
 osc1_fine = 28,
 osc1_ctrlA = 29,
 osc1_ctrlB = 30,
 osc1_phase = 31,
 osc1_wave = 32,
 osc1_wtmix = 33,
 osc1_udet = 34,
 osc1_uwid = 35,
 osc1_ucnt = 36,
 osc1_uoct = 37,
 osc1_uden = 38,
 osc1_pan = 39,
 osc1_ana = 40,
 osc1_inv = 41,
 osc1_key = 42,
 osc1_mixto = 43,
 osc2_type = 44,
 osc2_oct = 45,
 osc2_note = 46,
 osc2_fine = 47,
 osc2_ctrlA = 48,
 osc2_ctrlB = 49,
 osc2_phase = 50,
 osc2_wave = 51,
 osc2_wtmix = 52,
 osc2_udet = 53,
 osc2_uwid = 54,
 osc2_ucnt = 55,
 osc2_uoct = 56,
 osc2_uden = 57,
 osc2_pan = 58,
 osc2_ana = 59,
 osc2_inv = 60,
 osc2_key = 61,
 osc2_mixto = 62,
 osc3_type = 63,
 osc3_oct = 64,
 osc3_note = 65,
 osc3_fine = 66,
 osc3_ctrlA = 67,
 osc3_ctrlB = 68,
 osc3_phase = 69,
 osc3_wave = 70,
 osc3_wtmix = 71,
 osc3_udet = 72,
 osc3_uwid = 73,
 osc3_ucnt = 74,
 osc3_uoct = 75,
 osc3_uden = 76,
 osc3_pan = 77,
 osc3_ana = 78,
 osc3_inv = 79,
 osc3_key = 80,
 osc3_mixto = 81,
 osc4_type = 82,
 osc4_oct = 83,
 osc4_note = 84,
 osc4_fine = 85,
 osc4_ctrlA = 86,
 osc4_ctrlB = 87,
 osc4_phase = 88,
 osc4_wave = 89,
 osc4_wtmix = 90,
 osc4_udet = 91,
 osc4_uwid = 92,
 osc4_ucnt = 93,
 osc4_uoct = 94,
 osc4_uden = 95,
 osc4_pan = 96,
 osc4_ana = 97,
 osc4_inv = 98,
 osc4_key = 99,
 osc4_mixto = 100,
 flt1_type = 101,
 flt1_mode = 102,
 flt1_cut = 103,
 flt1_res = 104,
 flt2_type = 105,
 flt2_mode = 106,
 flt2_cut = 107,
 flt2_res = 108,
 flt_rout = 109,
 flt_link = 110,
 flt_balance = 111,
 flt_keytrack = 112,
 env1_att = 113,
 env1_dec = 114,
 env1_sus = 115,
 env1_slt = 116,
 env1_sll = 117,
 env1_rel = 118,
 env1_att_crv = 119,
 env1_dec_crv = 120,
 env1_slp_crv = 121,
 env1_rel_crv = 122,
 env1_target1 = 123,
 env1_amt1 = 124,
 env1_vel1 = 125,
 env1_target2 = 126,
 env1_amt2 = 127,
 env1_vel2 = 128,
 env2_att = 129,
 env2_dec = 130,
 env2_sus = 131,
 env2_slt = 132,
 env2_sll = 133,
 env2_rel = 134,
 env2_att_crv = 135,
 env2_dec_crv = 136,
 env2_slp_crv = 137,
 env2_rel_crv = 138,
 env2_target1 = 139,
 env2_amt1 = 140,
 env2_vel1 = 141,
 env2_target2 = 142,
 env2_amt2 = 143,
 env2_vel2 = 144,
 env3_att = 145,
 env3_dec = 146,
 env3_sus = 147,
 env3_slt = 148,
 env3_sll = 149,
 env3_rel = 150,
 env3_att_crv = 151,
 env3_dec_crv = 152,
 env3_slp_crv = 153,
 env3_rel_crv = 154,
 env3_target1 = 155,
 env3_amt1 = 156,
 env3_vel1 = 157,
 env3_target2 = 158,
 env3_amt2 = 159,
 env3_vel2 = 160,
 env4_att = 161,
 env4_dec = 162,
 env4_sus = 163,
 env4_slt = 164,
 env4_sll = 165,
 env4_rel = 166,
 env4_att_crv = 167,
 env4_dec_crv = 168,
 env4_slp_crv = 169,
 env4_rel_crv = 170,
 env4_target1 = 171,
 env4_amt1 = 172,
 env4_vel1 = 173,
 env4_target2 = 174,
 env4_amt2 = 175,
 env4_vel2 = 176,
 lfo1_rate = 177,
 lfo1_time = 178,
 lfo1_sym = 179,
 lfo1_sync = 180,
 lfo1_mono = 181,
 lfo1_morph = 182,
 lfo1_phase = 183,
 lfo1_form = 184,
 lfo1_amp = 185,
 lfo1_fadein = 186,
 lfo1_target1 = 187,
 lfo1_amt1 = 188,
 lfo1_vel1 = 189,
 lfo1_target2 = 190,
 lfo1_amt2 = 191,
 lfo1_vel2 = 192,
 lfo2_rate = 193,
 lfo2_time = 194,
 lfo2_sym = 195,
 lfo2_sync = 196,
 lfo2_mono = 197,
 lfo2_morph = 198,
 lfo2_phase = 199,
 lfo2_form = 200,
 lfo2_amp = 201,
 lfo2_fadein = 202,
 lfo2_target1 = 203,
 lfo2_amt1 = 204,
 lfo2_vel1 = 205,
 lfo2_target2 = 206,
 lfo2_amt2 = 207,
 lfo2_vel2 = 208,
 lfo3_rate = 209,
 lfo3_time = 210,
 lfo3_sym = 211,
 lfo3_sync = 212,
 lfo3_mono = 213,
 lfo3_morph = 214,
 lfo3_phase = 215,
 lfo3_form = 216,
 lfo3_amp = 217,
 lfo3_fadein = 218,
 lfo3_target1 = 219,
 lfo3_amt1 = 220,
 lfo3_vel1 = 221,
 lfo3_target2 = 222,
 lfo3_amt2 = 223,
 lfo3_vel2 = 224,
 lfo4_rate = 225,
 lfo4_time = 226,
 lfo4_sym = 227,
 lfo4_sync = 228,
 lfo4_mono = 229,
 lfo4_morph = 230,
 lfo4_phase = 231,
 lfo4_form = 232,
 lfo4_amp = 233,
 lfo4_fadein = 234,
 lfo4_target1 = 235,
 lfo4_amt1 = 236,
 lfo4_vel1 = 237,
 lfo4_target2 = 238,
 lfo4_amt2 = 239,
 lfo4_vel2 = 240,
 shp_mode = 241,
 shp_band = 242,
 shp_drive = 243,
 shp_bit = 244,
 shp_sr = 245,
 shp_hicut = 246,
 shp_lowcut = 247,
 shp_wet = 248,
 shp_hq = 249,
 phs_stages = 250,
 phs_freq = 251,
 phs_fback = 252,
 phs_spread = 253,
 phs_rate = 254,
 phs_depth = 255,
 phs_wet = 256,
 phs_pre = 257,
 chr_delay = 258,
 chr_mode = 259,
 chr_fback = 260,
 chr_rate = 261,
 chr_depth = 262,
 chr_wide = 263,
 chr_hicut = 264,
 chr_lowcut = 265,
 chr_wet = 266,
 del_timeL = 267,
 del_timeR = 268,
 del_stimeL = 269,
 del_stimeR = 270,
 del_pingpong = 271,
 del_sync = 272,
 del_rate = 273,
 del_fback = 274,
 del_wide = 275,
 del_modulate = 276,
 del_color = 277,
 del_wet = 278,
 rev_mode = 279,
 rev_sync = 280,
 rev_pretime = 281,
 rev_pretimeS = 282,
 rev_damp = 283,
 rev_wide = 284,
 rev_decay = 285,
 rev_color = 286,
 rev_wet = 287,
 slot1_Src1 = 288,
 slot1_Src2 = 289,
 slot1_Amt1 = 290,
 slot1_Trg1 = 291,
 slot1_Amt2 = 292,
 slot1_Trg2 = 293,
 slot1_Amt3 = 294,
 slot1_Trg3 = 295,
 slot1_Amt4 = 296,
 slot1_Trg4 = 297,
 slot2_Src1 = 298,
 slot2_Src2 = 299,
 slot2_Amt1 = 300,
 slot2_Trg1 = 301,
 slot2_Amt2 = 302,
 slot2_Trg2 = 303,
 slot2_Amt3 = 304,
 slot2_Trg3 = 305,
 slot2_Amt4 = 306,
 slot2_Trg4 = 307,
 slot3_Src1 = 308,
 slot3_Src2 = 309,
 slot3_Amt1 = 310,
 slot3_Trg1 = 311,
 slot3_Amt2 = 312,
 slot3_Trg2 = 313,
 slot3_Amt3 = 314,
 slot3_Trg3 = 315,
 slot3_Amt4 = 316,
 slot3_Trg4 = 317,
 slot4_Src1 = 318,
 slot4_Src2 = 319,
 slot4_Amt1 = 320,
 slot4_Trg1 = 321,
 slot4_Amt2 = 322,
 slot4_Trg2 = 323,
 slot4_Amt3 = 324,
 slot4_Trg3 = 325,
 slot4_Amt4 = 326,
 slot4_Trg4 = 327,
 slot5_Src1 = 328,
 slot5_Src2 = 329,
 slot5_Amt1 = 330,
 slot5_Trg1 = 331,
 slot5_Amt2 = 332,
 slot5_Trg2 = 333,
 slot5_Amt3 = 334,
 slot5_Trg3 = 335,
 slot5_Amt4 = 336,
 slot5_Trg4 = 337,
 slot6_Src1 = 338,
 slot6_Src2 = 339,
 slot6_Amt1 = 340,
 slot6_Trg1 = 341,
 slot6_Amt2 = 342,
 slot6_Trg2 = 343,
 slot6_Amt3 = 344,
 slot6_Trg3 = 345,
 slot6_Amt4 = 346,
 slot6_Trg4 = 347,
 slot7_Src1 = 348,
 slot7_Src2 = 349,
 slot7_Amt1 = 350,
 slot7_Trg1 = 351,
 slot7_Amt2 = 352,
 slot7_Trg2 = 353,
 slot7_Amt3 = 354,
 slot7_Trg3 = 355,
 slot7_Amt4 = 356,
 slot7_Trg4 = 357,
 slot8_Src1 = 358,
 slot8_Src2 = 359,
 slot8_Amt1 = 360,
 slot8_Trg1 = 361,
 slot8_Amt2 = 362,
 slot8_Trg2 = 363,
 slot8_Amt3 = 364,
 slot8_Trg3 = 365,
 slot8_Amt4 = 366,
 slot8_Trg4 = 367,
 slot9_Src1 = 368,
 slot9_Src2 = 369,
 slot9_Amt1 = 370,
 slot9_Trg1 = 371,
 slot9_Amt2 = 372,
 slot9_Trg2 = 373,
 slot9_Amt3 = 374,
 slot9_Trg3 = 375,
 slot9_Amt4 = 376,
 slot9_Trg4 = 377,
 slot10_Src1 = 378,
 slot10_Src2 = 379,
 slot10_Amt1 = 380,
 slot10_Trg1 = 381,
 slot10_Amt2 = 382,
 slot10_Trg2 = 383,
 slot10_Amt3 = 384,
 slot10_Trg3 = 385,
 slot10_Amt4 = 386,
 slot10_Trg4 = 387,
 slot11_Src1 = 388,
 slot11_Src2 = 389,
 slot11_Amt1 = 390,
 slot11_Trg1 = 391,
 slot11_Amt2 = 392,
 slot11_Trg2 = 393,
 slot11_Amt3 = 394,
 slot11_Trg3 = 395,
 slot11_Amt4 = 396,
 slot11_Trg4 = 397,
 slot12_Src1 = 398,
 slot12_Src2 = 399,
 slot12_Amt1 = 400,
 slot12_Trg1 = 401,
 slot12_Amt2 = 402,
 slot12_Trg2 = 403,
 slot12_Amt3 = 404,
 slot12_Trg3 = 405,
 slot12_Amt4 = 406,
 slot12_Trg4 = 407,
 slot13_Src1 = 408,
 slot13_Src2 = 409,
 slot13_Amt1 = 410,
 slot13_Trg1 = 411,
 slot13_Amt2 = 412,
 slot13_Trg2 = 413,
 slot13_Amt3 = 414,
 slot13_Trg3 = 415,
 slot13_Amt4 = 416,
 slot13_Trg4 = 417,
 slot14_Src1 = 418,
 slot14_Src2 = 419,
 slot14_Amt1 = 420,
 slot14_Trg1 = 421,
 slot14_Amt2 = 422,
 slot14_Trg2 = 423,
 slot14_Amt3 = 424,
 slot14_Trg3 = 425,
 slot14_Amt4 = 426,
 slot14_Trg4 = 427,
 slot15_Src1 = 428,
 slot15_Src2 = 429,
 slot15_Amt1 = 430,
 slot15_Trg1 = 431,
 slot15_Amt2 = 432,
 slot15_Trg2 = 433,
 slot15_Amt3 = 434,
 slot15_Trg3 = 435,
 slot15_Amt4 = 436,
 slot15_Trg4 = 437,
 osc1_mute = 438,
 osc2_mute = 439,
 osc3_mute = 440,
 osc4_mute = 441,
 stp1_start1 = 442,
 stp1_start2 = 443,
 stp1_start3 = 444,
 stp1_start4 = 445,
 stp1_start5 = 446,
 stp1_start6 = 447,
 stp1_start7 = 448,
 stp1_start8 = 449,
 stp1_start9 = 450,
 stp1_start10 = 451,
 stp1_start11 = 452,
 stp1_start12 = 453,
 stp1_start13 = 454,
 stp1_start14 = 455,
 stp1_start15 = 456,
 stp1_start16 = 457,
 stp1_end1 = 458,
 stp1_end2 = 459,
 stp1_end3 = 460,
 stp1_end4 = 461,
 stp1_end5 = 462,
 stp1_end6 = 463,
 stp1_end7 = 464,
 stp1_end8 = 465,
 stp1_end9 = 466,
 stp1_end10 = 467,
 stp1_end11 = 468,
 stp1_end12 = 469,
 stp1_end13 = 470,
 stp1_end14 = 471,
 stp1_end15 = 472,
 stp1_end16 = 473,
 stp1_crvX1 = 474,
 stp1_crvX2 = 475,
 stp1_crvX3 = 476,
 stp1_crvX4 = 477,
 stp1_crvX5 = 478,
 stp1_crvX6 = 479,
 stp1_crvX7 = 480,
 stp1_crvX8 = 481,
 stp1_crvX9 = 482,
 stp1_crvX10 = 483,
 stp1_crvX11 = 484,
 stp1_crvX12 = 485,
 stp1_crvX13 = 486,
 stp1_crvX14 = 487,
 stp1_crvX15 = 488,
 stp1_crvX16 = 489,
 stp1_crvY1 = 490,
 stp1_crvY2 = 491,
 stp1_crvY3 = 492,
 stp1_crvY4 = 493,
 stp1_crvY5 = 494,
 stp1_crvY6 = 495,
 stp1_crvY7 = 496,
 stp1_crvY8 = 497,
 stp1_crvY9 = 498,
 stp1_crvY10 = 499,
 stp1_crvY11 = 500,
 stp1_crvY12 = 501,
 stp1_crvY13 = 502,
 stp1_crvY14 = 503,
 stp1_crvY15 = 504,
 stp1_crvY16 = 505,
 stp1_repeat1 = 506,
 stp1_repeat2 = 507,
 stp1_repeat3 = 508,
 stp1_repeat4 = 509,
 stp1_repeat5 = 510,
 stp1_repeat6 = 511,
 stp1_repeat7 = 512,
 stp1_repeat8 = 513,
 stp1_repeat9 = 514,
 stp1_repeat10 = 515,
 stp1_repeat11 = 516,
 stp1_repeat12 = 517,
 stp1_repeat13 = 518,
 stp1_repeat14 = 519,
 stp1_repeat15 = 520,
 stp1_repeat16 = 521,
 stp1_rate = 522,
 stp1_time = 523,
 stp1_mode = 524,
 stp1_start = 525,
 stp1_stop = 526,
 stp1_mono = 527,
 stp1_rtrg = 528,
 stp1_loop = 529,
 stp1_hold1 = 530,
 stp1_hold2 = 531,
 stp1_hold3 = 532,
 stp1_hold4 = 533,
 stp1_hold5 = 534,
 stp1_hold6 = 535,
 stp1_hold7 = 536,
 stp1_hold8 = 537,
 stp1_hold9 = 538,
 stp1_hold10 = 539,
 stp1_hold11 = 540,
 stp1_hold12 = 541,
 stp1_hold13 = 542,
 stp1_hold14 = 543,
 stp1_hold15 = 544,
 stp1_hold16 = 545,
 stp2_start1 = 546,
 stp2_start2 = 547,
 stp2_start3 = 548,
 stp2_start4 = 549,
 stp2_start5 = 550,
 stp2_start6 = 551,
 stp2_start7 = 552,
 stp2_start8 = 553,
 stp2_start9 = 554,
 stp2_start10 = 555,
 stp2_start11 = 556,
 stp2_start12 = 557,
 stp2_start13 = 558,
 stp2_start14 = 559,
 stp2_start15 = 560,
 stp2_start16 = 561,
 stp2_end1 = 562,
 stp2_end2 = 563,
 stp2_end3 = 564,
 stp2_end4 = 565,
 stp2_end5 = 566,
 stp2_end6 = 567,
 stp2_end7 = 568,
 stp2_end8 = 569,
 stp2_end9 = 570,
 stp2_end10 = 571,
 stp2_end11 = 572,
 stp2_end12 = 573,
 stp2_end13 = 574,
 stp2_end14 = 575,
 stp2_end15 = 576,
 stp2_end16 = 577,
 stp2_crvX1 = 578,
 stp2_crvX2 = 579,
 stp2_crvX3 = 580,
 stp2_crvX4 = 581,
 stp2_crvX5 = 582,
 stp2_crvX6 = 583,
 stp2_crvX7 = 584,
 stp2_crvX8 = 585,
 stp2_crvX9 = 586,
 stp2_crvX10 = 587,
 stp2_crvX11 = 588,
 stp2_crvX12 = 589,
 stp2_crvX13 = 590,
 stp2_crvX14 = 591,
 stp2_crvX15 = 592,
 stp2_crvX16 = 593,
 stp2_crvY1 = 594,
 stp2_crvY2 = 595,
 stp2_crvY3 = 596,
 stp2_crvY4 = 597,
 stp2_crvY5 = 598,
 stp2_crvY6 = 599,
 stp2_crvY7 = 600,
 stp2_crvY8 = 601,
 stp2_crvY9 = 602,
 stp2_crvY10 = 603,
 stp2_crvY11 = 604,
 stp2_crvY12 = 605,
 stp2_crvY13 = 606,
 stp2_crvY14 = 607,
 stp2_crvY15 = 608,
 stp2_crvY16 = 609,
 stp2_repeat1 = 610,
 stp2_repeat2 = 611,
 stp2_repeat3 = 612,
 stp2_repeat4 = 613,
 stp2_repeat5 = 614,
 stp2_repeat6 = 615,
 stp2_repeat7 = 616,
 stp2_repeat8 = 617,
 stp2_repeat9 = 618,
 stp2_repeat10 = 619,
 stp2_repeat11 = 620,
 stp2_repeat12 = 621,
 stp2_repeat13 = 622,
 stp2_repeat14 = 623,
 stp2_repeat15 = 624,
 stp2_repeat16 = 625,
 stp2_rate = 626,
 stp2_time = 627,
 stp2_mode = 628,
 stp2_start = 629,
 stp2_stop = 630,
 stp2_mono = 631,
 stp2_rtrg = 632,
 stp2_loop = 633,
 stp2_hold1 = 634,
 stp2_hold2 = 635,
 stp2_hold3 = 636,
 stp2_hold4 = 637,
 stp2_hold5 = 638,
 stp2_hold6 = 639,
 stp2_hold7 = 640,
 stp2_hold8 = 641,
 stp2_hold9 = 642,
 stp2_hold10 = 643,
 stp2_hold11 = 644,
 stp2_hold12 = 645,
 stp2_hold13 = 646,
 stp2_hold14 = 647,
 stp2_hold15 = 648,
 stp2_hold16 = 649,
 arp_on = 650,
 arp_length = 651,
 arp_speed = 652,
 arp_swing = 653,
 arp_mode = 654,
 arp_octave = 655,
 arp_velocity = 656,
 arp_wrap = 657,
 arp_vel1 = 658,
 arp_vel2 = 659,
 arp_vel3 = 660,
 arp_vel4 = 661,
 arp_vel5 = 662,
 arp_vel6 = 663,
 arp_vel7 = 664,
 arp_vel8 = 665,
 arp_vel9 = 666,
 arp_vel10 = 667,
 arp_vel11 = 668,
 arp_vel12 = 669,
 arp_vel13 = 670,
 arp_vel14 = 671,
 arp_vel15 = 672,
 arp_vel16 = 673,
 arp_hold1 = 674,
 arp_hold2 = 675,
 arp_hold3 = 676,
 arp_hold4 = 677,
 arp_hold5 = 678,
 arp_hold6 = 679,
 arp_hold7 = 680,
 arp_hold8 = 681,
 arp_hold9 = 682,
 arp_hold10 = 683,
 arp_hold11 = 684,
 arp_hold12 = 685,
 arp_hold13 = 686,
 arp_hold14 = 687,
 arp_hold15 = 688,
 arp_hold16 = 689,
 arp_note1 = 690,
 arp_note2 = 691,
 arp_note3 = 692,
 arp_note4 = 693,
 arp_note5 = 694,
 arp_note6 = 695,
 arp_note7 = 696,
 arp_note8 = 697,
 arp_note9 = 698,
 arp_note10 = 699,
 arp_note11 = 700,
 arp_note12 = 701,
 arp_note13 = 702,
 arp_note14 = 703,
 arp_note15 = 704,
 arp_note16 = 705,
 shp_mute = 706,
 phs_mute = 707,
 chr_mute = 708,
 del_mute = 709,
 rev_mute = 710,
 warm = 711,
 boost = 712,
 soft = 713,
 macro1 = 714,
 macro2 = 715,
 macro3 = 716,
 macro4 = 717,
 pitch_shift = 718,
 pitch_fine = 719,
 bend_wheel = 720,
 mod_wheel = 721,
 anticlick = 722,
 osc_all_pt = 723,
 lfo_all_rt = 724,
 parameter_count = 725
};
}}



// ---- matrix_target_ids.h ----

// Generated from the measured raw destination schemas, not display-menu positions.
// Source SHA256: 5bafac1464790590718dcb7846ddf442b24c0794b1bea842e23ef2ace1149c59
namespace spirebridge {
inline constexpr int matrix_parameter[230]={
 -1,21,22,23,24,27,29,30,31,33,34,38,35,39,43,46,48,49,50,52,
 53,57,54,58,62,65,67,68,69,71,72,76,73,77,81,84,86,87,88,90,
 91,95,92,96,100,103,104,107,108,111,113,114,115,116,117,118,-1,-1,129,130,
 131,132,133,134,-1,-1,145,146,147,148,149,150,-1,-1,161,162,163,164,165,166,
 -1,-1,177,179,183,182,185,-1,-1,193,195,199,198,201,-1,-1,209,211,215,214,
 217,-1,-1,225,227,231,230,233,-1,-1,243,244,245,246,247,248,251,252,253,254,
 255,256,258,260,261,262,263,264,265,266,267,268,274,277,275,276,273,278,281,285,
 283,286,284,287,7,9,12,13,14,15,16,17,18,19,20,-1,-1,-1,-1,-1,
 -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
 -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
 -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,651,653,714,715,716,
 717,5,522,626,32,51,70,89,723,724
};
inline constexpr int matrix_curve_type[230]={
 -1,0,0,0,0,1,0,3,0,4,0,0,0,0,0,1,0,3,0,4,
 0,0,0,0,0,1,0,3,0,4,0,0,0,0,0,1,0,3,0,4,
 0,0,0,0,0,2,0,2,0,0,0,0,0,0,0,0,-1,-1,0,0,
 0,0,0,0,-1,-1,0,0,0,0,0,0,-1,-1,0,0,0,0,0,0,
 -1,-1,0,0,0,0,0,-1,-1,0,0,0,0,0,-1,-1,0,0,0,0,
 0,-1,-1,0,0,0,0,0,-1,-1,0,0,0,0,0,0,0,0,0,0,
 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,-1,-1,-1,-1,-1,
 -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
 -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
 -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,0,0,0,0,0,
 0,0,0,0,0,0,0,0,0,0
};
inline constexpr int matrix_depth_parameter[230]={
 -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
 -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
 -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,124,127,-1,-1,
 -1,-1,-1,-1,140,143,-1,-1,-1,-1,-1,-1,156,159,-1,-1,-1,-1,-1,-1,
 172,175,-1,-1,-1,-1,-1,188,191,-1,-1,-1,-1,-1,204,207,-1,-1,-1,-1,
 -1,220,223,-1,-1,-1,-1,-1,236,239,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
 -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
 -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,290,292,294,296,300,
 302,304,306,310,312,314,316,320,322,324,326,330,332,334,336,340,342,344,346,350,
 352,354,356,360,362,364,366,370,372,374,376,380,382,384,386,390,392,394,396,400,
 402,404,406,410,412,414,416,420,422,424,426,430,432,434,436,-1,-1,-1,-1,-1,
 -1,-1,-1,-1,-1,-1,-1,-1,-1,-1
};
}


namespace spirebridge {
// Bounded, allocation-free compiler for the known static source/target controls.
// One shared configuration, not one copy per voice. Do not race compile/evaluate.
// Getter routes are valid until the next compile; copying would invalidate depth
// pointers, so this object deliberately has no copy/move operations.
class PreparedMatrix {
 static constexpr int MaxSpecs=76,MaxRoutes=136;
 struct Spec {int target=0,source1=-1,source2=-1,amountParameter=-1;float amount=0,velocity=0;};
 struct Draft {int target,source;float amount,velocity;};
 std::array<MatrixRoute,MaxRoutes> routes_{};
 std::array<std::array<MatrixDepthMod,32>,MaxRoutes> depth_{};
 std::array<int,230> counts_{},offsets_{};std::array<int,32>sourceUsage_{};bool valid_=false;const char*reason_="not compiled";int rejected_=-1,dropped_=0;
 bool fail(int parameter,const char*reason){valid_=false;reason_=reason;rejected_=parameter;return false;}
 public:
 PreparedMatrix()=default;PreparedMatrix(const PreparedMatrix&)=delete;PreparedMatrix&operator=(const PreparedMatrix&)=delete;
 bool compile(const float*p,int count){valid_=false;counts_.fill(0);offsets_.fill(0);sourceUsage_.fill(0);dropped_=0;rejected_=-1;
  if(!p||(count!=714&&count!=725))return fail(-1,"unknown parameter schema");
  for(int i=0;i<count;i++)if(!std::isfinite(p[i])||p[i]<0||p[i]>1)return fail(i,"invalid normalized value");
  auto choice=[](float v){return int(v*999.98999f);};auto signedAmount=[](float v){return v*2.f-1.f;};
  std::array<Spec,MaxSpecs> specs{};int specCount=0;std::array<int,725> parent;parent.fill(-1);
  for(int slot=0;slot<15;slot++){int b=parameter::slot1_Src1+slot*10;int first=choice(p[b])-1,second=choice(p[b+1])-1;
   if(first>31||second>31)return fail(b,"unknown source ID");if(first==-1&&second==-1)continue;
   for(int d=0;d<4;d++){int amount=b+2+d*2;specs[specCount]={choice(p[amount+1]),first,second,amount,signedAmount(p[amount]),0};parent[amount]=specCount++;}
  }
  for(int family=0;family<2;family++)for(int source=0;source<4;source++)for(int d=0;d<2;d++){
   int target=(family?parameter::lfo1_target1:parameter::env1_target1)+source*16+d*3,amount=target+1;
   specs[specCount]={choice(p[target]),(family?8:4)+source,-1,amount,signedAmount(p[amount]),signedAmount(p[amount+1])};parent[amount]=specCount++;
  }
  auto mark=[&](const Spec&s,bool nested){int required=(s.target>=82&&s.target<=154)||(s.target>=215&&s.target<=(nested?220:223))?2:1;for(int source:{s.source1,s.source2})if(source>=0)sourceUsage_[source]=std::max(sourceUsage_[source],required);};
  for(int i=0;i<specCount;i++)if(specs[i].target>0&&specs[i].target<=229&&matrix_depth_parameter[specs[i].target]>=0)mark(specs[i],true);
  std::array<Draft,MaxRoutes> draft{};int total=0;
  for(int i=0;i<specCount;i++){auto&s=specs[i];if(s.target==0)continue;if(s.target>229)return fail(s.amountParameter+1,"unknown destination");if(matrix_depth_parameter[s.target]>=0)continue;
   if(matrix_parameter[s.target]<0)return fail(s.amountParameter+1,"unknown destination");mark(s,false);
   for(int source:{s.source1,s.source2}){if(source<0)continue;if(counts_[s.target]>=31){dropped_++;continue;}if(total>=MaxRoutes)return fail(-1,"route pool capacity exceeded");draft[total++]={s.target,source,s.amount,s.velocity};counts_[s.target]++;}
  }
  int cursor=0;for(int target=1;target<230;target++){offsets_[target]=cursor;cursor+=counts_[target];}
  std::array<int,230> inserted{};
  for(int i=0;i<total;i++){auto&d=draft[i];int index=offsets_[d.target]+inserted[d.target]++;auto&r=routes_[index];r.source=d.source;r.amount=d.amount;r.velocity=d.velocity;r.depth=depth_[index].data();r.depthCount=0;}
  for(int i=0;i<specCount;i++){auto&m=specs[i];if(m.target<1||m.target>229)continue;int amount=matrix_depth_parameter[m.target];if(amount<0||parent[amount]<0)continue;auto&owner=specs[parent[amount]];int target=owner.target;if(target<1||target>229)continue;
   for(int j=0;j<counts_[target];j++){int index=offsets_[target]+j;auto&r=routes_[index];if(r.source!=owner.source1&&r.source!=owner.source2)continue;if(r.depthCount>=32)return fail(amount,"native_inline_depth_capacity_exceeded");depth_[index][r.depthCount++]={m.amount,m.velocity,m.source1,m.source2};}
  }
  valid_=true;reason_="prepared routes compiled; source lifecycle and DSP binding unassessed";return true;
 }
 bool valid()const{return valid_;}const char*reason()const{return reason_;}int rejectedParameter()const{return rejected_;}int droppedRoutes()const{return dropped_;}
 int sourceUsage(int source)const{return valid_&&source>=0&&source<32?sourceUsage_[source]:0;}
 int count(int target)const{return valid_&&target>0&&target<230?counts_[target]:0;}
 const MatrixRoute*routes(int target)const{return count(target)?routes_.data()+offsets_[target]:nullptr;}
};
}



// ---- modulation_vector_prepared.h ----

// ---- modulation_vector.h ----

namespace spirebridge {
// Audio-rate prepared-route evaluation. Destination-specific clamping is explicit:
// native has both unclamped and [0,1] vector paths. No source generation/route compiler.
inline bool evaluateModulationVector(const float*base,float*out,int type,const MatrixRoute*routes,int count,const MatrixSources&s,bool clamp){
 if(!base||!out||s.frames<1||type<0||type>5||count<0||count>32||(count&&!routes))return false;
 auto control=[](float x){return std::isfinite(x)&&x>=-1&&x<=1;};
 for(int r=0;r<count;r++){auto&a=routes[r];if(a.source<0||a.source>=32||!control(a.amount)||!control(a.velocity)||a.depthCount<0||a.depthCount>32||(a.depthCount&&!a.depth))return false;for(int j=0;j<a.depthCount;j++){auto&d=a.depth[j];if(!control(d.amount)||!control(d.velocity)||d.source1< -1||d.source1>=32||d.source2< -1||d.source2>=32)return false;}}
 for(int frame=0;frame<s.frames;frame++){
  if(!std::isfinite(base[frame]))return false;float sum=0;
  auto source=[&](int index){return index>=0&&s.channel[index]?s.channel[index][frame]:0.f;};
  auto velocity=[&](float amount,float&value){if(amount>0){if(!s.velocity||!std::isfinite(s.velocity[frame]))return false;value*=((1.f-amount)+amount*s.velocity[frame]);}else if(amount<0){if(!s.inverseVelocity||!std::isfinite(s.inverseVelocity[frame]))return false;value*=((amount+1.f)-amount*s.inverseVelocity[frame]);}return true;};
  for(int i=0;i<count;i++){auto&r=routes[i];if(!s.channel[r.source])continue;float amount=modulationAmountSigned(r.amount,type);
   for(int j=0;j<r.depthCount;j++){auto&d=r.depth[j];float position=d.amount*15.5f+15.5f;int index=int(position),next=index<31?index+1:0;float depth=modulation_normal[index]+(modulation_normal[next]-modulation_normal[index])*(position-index);
    if(d.source1>=0&&!(s.absentDepthSources&(uint32_t(1)<<d.source1)))amount+=source(d.source1)*depth;if(d.source2>=0&&!(s.absentDepthSources&(uint32_t(1)<<d.source2)))amount+=depth*source(d.source2);
    if(!velocity(d.velocity,amount))return false;
   }
   if(!velocity(r.velocity,amount))return false;amount*=source(r.source);sum+=amount;
  }
  float result=base[frame]+sum;if(!std::isfinite(result))return false;out[frame]=clamp?std::clamp(result,0.f,1.f):result;
 }
 // Native bounded vector destinations resolve an exceptional arithmetic result to the lower clamp.
 if(clamp&&std::any_of(s.exceptionalLfo.begin(),s.exceptionalLfo.end(),[](const bool*p){return p!=nullptr;}))
  for(int f=0;f<s.frames;f++)if(modulationExceptionalAt(routes,count,s,f,0))out[f]=0.f;
 return true;
}
}


#include <cstdint>
namespace spirebridge {
// Allocation-free route-major evaluator. Caller owns scratch[frames]; distinct
// base/output/scratch buffers required. Curves are evaluated once per route/depth,
// then linear buffer loops mirror native vector arithmetic order.
inline bool evaluateModulationVectorPrepared(const float*base,float*out,float*scratch,int capacity,int type,const MatrixRoute*routes,int count,const MatrixSources&s,bool clamp,uint32_t absentDepthSources=0){
 if(!base||!out||!scratch||base==out||scratch==out||scratch==base||s.frames<1||capacity<s.frames||type<0||type>5||count<0||count>32||(count&&!routes))return false;
 absentDepthSources|=s.absentDepthSources;
 auto control=[](float v){return std::isfinite(v)&&v>=-1&&v<=1;};
 for(int i=0;i<count;i++){auto&r=routes[i];if(r.source<0||r.source>=32||!control(r.amount)||!control(r.velocity)||r.depthCount<0||r.depthCount>32||(r.depthCount&&!r.depth))return false;for(int j=0;j<r.depthCount;j++){auto&d=r.depth[j];if(!control(d.amount)||!control(d.velocity)||d.source1< -1||d.source1>=32||d.source2< -1||d.source2>=32)return false;}}
 for(int f=0;f<s.frames;f++)out[f]=0;
 auto velocity=[&](float amount){if(amount>0){if(!s.velocity)return false;float offset=1.f-amount;for(int f=0;f<s.frames;f++)scratch[f]*=offset+amount*s.velocity[f];}else if(amount<0){if(!s.inverseVelocity)return false;float offset=amount+1.f;for(int f=0;f<s.frames;f++)scratch[f]*=offset-amount*s.inverseVelocity[f];}return true;};
 for(int i=0;i<count;i++){auto&r=routes[i];if(!s.channel[r.source])continue;float main=modulationAmountSigned(r.amount,type);for(int f=0;f<s.frames;f++)scratch[f]=main;
  for(int j=0;j<r.depthCount;j++){auto&d=r.depth[j];float p=d.amount*15.5f+15.5f;int index=int(p),next=index<31?index+1:0;float depth=modulation_normal[index]+(modulation_normal[next]-modulation_normal[index])*(p-index);
   if(d.source1>=0&&!(absentDepthSources&(uint32_t(1)<<d.source1))&&s.channel[d.source1])for(int f=0;f<s.frames;f++)scratch[f]+=s.channel[d.source1][f]*depth;
   if(d.source2>=0&&!(absentDepthSources&(uint32_t(1)<<d.source2))&&s.channel[d.source2])for(int f=0;f<s.frames;f++)scratch[f]+=depth*s.channel[d.source2][f];
   if(!velocity(d.velocity))return false;
  }
  if(!velocity(r.velocity))return false;
  for(int f=0;f<s.frames;f++){float contribution=scratch[f]*s.channel[r.source][f];out[f]+=contribution;}
 }
 for(int f=0;f<s.frames;f++){float result=base[f]+out[f];if(!std::isfinite(result))return false;out[f]=clamp?std::clamp(result,0.f,1.f):result;}
 // Native bounded vector destinations resolve an exceptional arithmetic result to the lower clamp.
 if(clamp&&std::any_of(s.exceptionalLfo.begin(),s.exceptionalLfo.end(),[](const bool*p){return p!=nullptr;}))
  for(int f=0;f<s.frames;f++)if(modulationExceptionalAt(routes,count,s,f,absentDepthSources))out[f]=0.f;
 return true;
}
}



// ---- midi_control_voice.h ----

// ---- glide.h ----

#include <algorithm>
#include <cmath>
namespace spirebridge {
inline bool glideStep(float normalized,float sampleRate,float&step){
 if(!std::isfinite(normalized)||normalized<0||normalized>1||!std::isfinite(sampleRate)||sampleRate<32000||sampleRate>192000)return false;
 static constexpr float curve[32]={0,.0017f,.0035f,.0053f,.0073f,.0094f,.0117f,.0143f,.0173f,.0207f,.0247f,.0293f,.0347f,.0412f,.0488f,.0579f,.0687f,.0816f,.0974f,.1164f,.1389f,.1668f,.2001f,.2409f,.2903f,.3499f,.4216f,.5071f,.6077f,.7238f,.855f,1};
 if(normalized==0){step=0;return true;}float p=normalized*31;int i=int(p),next=i<31?i+1:0;float time=curve[i]+(curve[next]-curve[i])*(p-i);step=1.f/(1.f+(4.f*sampleRate)*time);return true;
}
class Glide {
 float start_=0,target_=0,current_=0,progress_=0,nextStep=0,step_=0;bool nextLog=false,log_=false;
 static float shape(float x){static constexpr float curve[32]={0,.0032f,.0064f,.0095f,.0126f,.0158f,.0192f,.0227f,.0266f,.0309f,.0358f,.0416f,.0484f,.0566f,.0669f,.0794f,.0947f,.1141f,.1377f,.1669f,.2025f,.245f,.2949f,.3528f,.4177f,.4889f,.5656f,.6471f,.7318f,.8195f,.9091f,1};float p=x*31;int i=int(p),next=i<31?i+1:0;return curve[i]+(curve[next]-curve[i])*(p-i);}
 public:
 // Settings are captured on start(), like the native per-note event. Changing
 // configure() does not retime a transition already in progress.
 bool configure(float knob,bool logarithmic,float sr=48000){float candidate;if(!glideStep(knob,sr,candidate))return false;nextStep=candidate;nextLog=logarithmic;return true;}
 bool start(float from,float target){if(!std::isfinite(from)||!std::isfinite(target))return false;start_=current_=from;target_=target;step_=nextStep;log_=nextLog;progress_=step_>0?1.f:0.f;return true;}
 bool reset(float pitch){if(!std::isfinite(pitch))return false;start_=target_=current_=pitch;progress_=0;return true;}
 bool applyEvent(float target,float step,bool logarithmic,bool restart,bool fromCurrent=true){if(!std::isfinite(target)||!std::isfinite(step)||step<0||step>1)return false;target_=target;step_=step;log_=logarithmic;if(step==0)progress_=0;else if(restart){if(fromCurrent)start_=current_;progress_=1;}return true;}
 bool setExternalStart(float value){if(!std::isfinite(value))return false;start_=value;return true;}
 float process(){if(progress_==0)return current_=target_;float difference=target_-start_;difference*=log_?shape(progress_):progress_;current_=target_-difference;progress_-=step_;if(progress_<0){progress_=0;start_=current_;}return current_;}
 float current()const{return current_;}float progress()const{return progress_;}float capturedStep()const{return step_;}
};
}



// ---- microtuning.h ----

#include <algorithm>
#include <cmath>
#include <vector>
namespace spirebridge {
// Prepared Scala degree map. Values are semitone offsets, including degree0=0
// and the final period. Preparation allocates off RT; map() never allocates.
// Native MIDI kernel35d0a8..35d205 maps pitch after bend/global tuning and
// before the separate Scala reference-frequency offset.
class MicroTuning {
 std::vector<float> degrees_;
 float root_=69,period_=12,fine_=0;
public:
 static bool referenceOffset(int choice,float& value){
  static constexpr float offsets[8]={-.002462f,-.001810f,-.001200f,-.000600f,0,.000621f,.001250f,.001900f};
  if(choice<0||choice>=8)return false;value=offsets[choice];return true;
 }
 bool prepare(const float* degrees,int count,float root=69,int reference=4){
  float fine;if(count<0||count>16777214||!std::isfinite(root)||root<0||root>127||!referenceOffset(reference,fine))return false;
  if(count){if(!degrees||degrees[0]!=0)return false;for(int i=0;i<=count;i++)if(!std::isfinite(degrees[i]))return false;}
  std::vector<float> next;if(count)next.assign(degrees,degrees+count+1);
  degrees_.swap(next);root_=root;period_=count?degrees_[count]:12;fine_=fine;return true;
 }
 bool enabled()const{return !degrees_.empty();}
 float referenceFine()const{return fine_;}
 bool map(float pitch,float& out)const{
  if(!std::isfinite(pitch))return false;if(!enabled()){out=pitch;return true;}
  const int count=int(degrees_.size())-1;const float n=float(count);
  float p=pitch*127.f;if(!std::isfinite(p))return false;
  const bool below=p<root_;
  float distance=below?root_-p:p-root_;distance/=n;
  if(!std::isfinite(distance)||distance>=2147483520.f)return false;
  float whole=std::trunc(distance),fraction;
  if(below){fraction=1.f-distance;fraction+=whole;}else fraction=distance-whole;
  float index=n*fraction;if(!std::isfinite(index)||index<0||index>n)return false;
  int i=int(index),j=i<count?i+1:0;float interpolation=index-std::trunc(index);
  float delta=degrees_[j]-degrees_[i];delta*=interpolation;
  float value=degrees_[i];value+=root_;
  if(below){float periods=float(int(distance)+1);periods*=period_;value-=periods;}
  else{float periods=whole*period_;value+=periods;}
  value+=delta;value=std::min(value,127.f);value=std::max(value,0.f);value*=1.f/127.f;
  if(!std::isfinite(value))return false;out=value;return true;
 }
};
}


#include <limits>

// ---- midi_velocity.h ----

#include <array>
#include <cmath>
namespace spirebridge {
inline bool midiVelocityTarget(int velocity,float&target){
 if(velocity<0||velocity>127)return false;
 static constexpr float curve[32]={0,.0058f,.0125f,.0201f,.0286f,.0381f,.0485f,.06f,.0725f,.0861f,.101f,.117f,.1344f,.1533f,.1736f,.1955f,.2191f,.2445f,.2718f,.3015f,.3336f,.3682f,.4056f,.4467f,.4913f,.5403f,.5946f,.655f,.7227f,.8005f,.8911f,1};
 float p=velocity*.24409449f;int i=int(p),next=i<31?i+1:0;target=curve[i]+(curve[next]-curve[i])*(p-i);return true;
}
class VelocitySmoother {
 float current_=0,target_=0,coefficient_=0;
 static const std::array<float,1024>&coefficients(){static const auto table=[](){std::array<float,1024>x{};double pi=std::acos(-1.);for(int i=0;i<1024;i++)x[i]=float(std::round(std::sin(pi*i/1024)*1000)/1000);return x;}();return table;}
 public:
 VelocitySmoother(){(void)coefficients();} // Prepare analytic coefficient table off RT.
 bool configure(float sampleRate,bool antiClick){if(!std::isfinite(sampleRate)||sampleRate<32000||sampleRate>192000)return false;float p=((antiClick?120.f:20000.f)*1023.f)/sampleRate;int i=int(p),next=i<1023?i+1:0;auto&t=coefficients();coefficient_=t[i]+(t[next]-t[i])*(p-i);return true;}
 bool reset(float value){if(!std::isfinite(value)||value<0||value>1)return false;current_=target_=value;return true;}
 // Caller decides when a NoteOn actually occurs and whether ENV1 cached attack-origin value is zero.
 // MIDI NoteOn velocity0 is an upstream NoteOff, not a call to this method.
 bool setTargetFromMidi(int velocity,bool jump){float value;if(!midiVelocityTarget(velocity,value))return false;target_=value;if(jump)current_=value;return true;}
 void snapToTarget(){current_=target_;}
 float process(){current_+=(target_-current_)*coefficient_;return current_;}
 float current()const{return current_;}float target()const{return target_;}float inverse()const{return 1.f-current_;}
 // Native VoiceMidi's shared glide/velocity block-idle policy belongs to caller.
};
}



// ---- mono_note_policy.h ----

#include <array>
#include <cmath>
namespace spirebridge {
struct MonoTransition {int frame=0,note=0,velocity=0,shape=0;float glideStep=0;int trigger[3]={0,0,0};float drift=0;int arpTrigger=0;};
// Raw native mono/global-note policy, not a full MIDI router. Drift is external.
// beginBlock() is required; native treats the first new chord in an empty block
// differently from a chord played while notes are already held.
// Duplicate noncurrent keys expose quirks in the original stack removal. The
// bounded model preserves defined outcomes but refuses further use if its native
// counter would become negative; reset() is then required.
class MonoNotePolicy {
 struct Key {int note=0,velocity=0;};std::array<Key,128>keys{};int count_=0,chordFrame=-1,mode_=0,shape_=0;float step_=0,sr=48000;bool antiClick=false;
 MonoTransition make(int frame,int note,int velocity,bool fresh)const{MonoTransition e;e.frame=frame;e.note=note;e.velocity=velocity;e.shape=shape_;
  if(velocity==0){e.trigger[0]=e.trigger[1]=e.trigger[2]=2;return e;}
  e.glideStep=fresh&&(mode_&1)?0.f:step_;
  if(e.glideStep==0&&antiClick&&mode_<=3)e.glideStep=441.f/sr;
  if(fresh||mode_>=4)e.trigger[0]=e.trigger[1]=e.trigger[2]=1;
  else if(mode_<2){e.trigger[1]=e.trigger[2]=1;}
  return e;
 }
 public:
 bool setShape(int shape){if(shape<0||shape>999)return false;shape_=shape;return true;}
 bool setMode(int mode){if(mode<0||mode>5)return false;mode_=mode;return true;}
 void setAntiClick(bool a){antiClick=a;} // live Anticlick
 bool configure(int mode,float glideStep,int shape,bool anti,float sampleRate=48000){if(mode<0||mode>5||shape<0||shape>999||!std::isfinite(glideStep)||glideStep<0||glideStep>1||!std::isfinite(sampleRate)||sampleRate<32000||sampleRate>192000)return false;mode_=mode;step_=glideStep;shape_=shape;antiClick=anti;sr=sampleRate;return true;}
 bool setGlideStep(float step){if(!std::isfinite(step)||step<0||step>1)return false;step_=step;return true;}
 void reset(){count_=0;chordFrame=-1;keys.fill(Key{});}void beginBlock(){chordFrame=-1;}
 MonoTransition generated(int frame,int note,int velocity,int packed) const {
  auto event=make(frame,note,velocity,packed==7);
  event.arpTrigger=packed;
  /* Stage 8 (factory SQ Acid Shaper, voice modes 2/3 vs Native): a tied (legato) arp note in the legato modes is an ordinary
     legato transition without retriggers; code 8 carries "arp event, no trigger groups" (bits 0..2 clear). */
  if(packed==6&&velocity>0&&(mode_==2||mode_==3))event.arpTrigger=8;
  return event;
 }
 int heldCount()const{return count_;}bool healthy()const{return count_>=0&&count_<=127;}
 int heldKey(int index)const{return healthy()&&index>=0&&index<count_?keys[index].note:-1;}
 template<class Emit>bool releaseAll(int frame,int lastFrame,Emit&&emit){
  if(!healthy()||frame<0)return false;
  // Preserve native duplicate-key removal/fallback quirks, including stale slots.
  const auto held=keys;const int original=count_;
  for(int i=0;i<original;i++){int at=held[i].note==held[original-1].note?lastFrame:frame;auto deliver=[&](const MonoTransition&t){if(at>=0)emit(t);};if(!noteOff(at<0?0:at,held[i].note,deliver))return false;}
  return healthy();
 }
 template<class Emit>bool noteOn(int frame,int note,int velocity,Emit&&emit){if(!healthy()||frame<0||note<0||note>127||velocity<1||velocity>127)return false;if(count_>126)return true;
  if(count_==0){keys[0]={note,velocity};count_=1;chordFrame=frame;emit(make(frame,note,velocity,true));return true;}
  auto&top=keys[count_-1];if(chordFrame==frame){if(top.note>=note)return true;top={note,velocity};emit(make(frame,note,velocity,true));return true;}
  if(top.note==note)top.velocity=velocity;else keys[count_++]={note,velocity};emit(make(frame,note,velocity,false));return true;
 }
 template<class Emit>bool noteOff(int frame,int note,Emit&&emit){if(!healthy()||frame<0||note<0||note>127)return false;int original=count_,current=count_;
  // Preserve the original fixed iteration bound and stale last slot. Replacing
  // this with a normal set erase changes retrigger/fallback behavior on duplicates.
  for(int i=0;i<original;i++)if(keys[i].note==note){int reduced=current-1;count_=reduced;if(i==reduced){if(reduced==0)emit(make(frame,note,0,false));else if(reduced>0){auto k=keys[reduced-1];emit(make(frame,k.note,k.velocity,false));}}
   else if(i<reduced)for(int j=i;j<reduced;j++)keys[j]=keys[j+1];current=reduced;
  }
  return healthy();
 }
};
}



// ---- note_random.h ----

#include <cstdint>
#include <cstring>
#include <cmath>
namespace spirebridge {
// Explicit state: construction/voice seed scheduling belongs to the MIDI router.
class NoteRandom {
 uint32_t a_=0,b_=0;float scale_=1.f/2147483648.f,bipolar_=0,unipolar_=0;
 static int32_t signedBits(uint32_t value){int32_t out;std::memcpy(&out,&value,4);return out;}
 public:
 bool seed(uint32_t a,uint32_t b,float scale=1.f/2147483648.f){if(!std::isfinite(scale)||scale<0)return false;a_=a;b_=b;scale_=scale;bipolar_=unipolar_=0;return true;}
 void noteOn(){uint32_t x=a_^b_;bipolar_=float(signedBits(b_))*scale_;uint32_t sum=b_+x;x^=sum;unipolar_=std::abs(float(signedBits(sum))*scale_);a_=x;b_=sum+x;}
 float bipolar()const{return bipolar_;}float unipolar()const{return unipolar_;}
};
}


namespace spirebridge {
struct MidiControlFrame {float pitch=0,keyFollow=0,velocity=0,inverseVelocity=1,randomBipolar=0,randomUnipolar=0;int packedTrigger=0,trigger[3]={0,0,0};};
// Continuous/awake MIDI control kernel. Caller handles native block sleeping,
// controller scaling, explicit reseeding, prepared Scala state and polyphonic allocation.
// Cold MD5 seeds match all17 native voices; per-note drift arrives in the event.
// Multiple transitions at one offset must all be applied before process().
class MidiControlVoice {
 Glide glide_;VelocitySmoother velocity_;NoteRandom random_;int lastNote=60,packed=0,trigger[3]={0,0,0};bool restartFromCurrent=true;float cachedBend_=0;
 public:
 MidiControlVoice(){glide_.reset(.4724f);velocity_.configure(48000,true);random_.seed(0x67452301u,0xefcdab89u);}
 bool setAntiClick(float sr,bool antiClick){return velocity_.configure(sr,antiClick);} // keeps the velocity state
 bool configure(float sr,bool antiClick,bool restart){if(!velocity_.configure(sr,antiClick))return false;restartFromCurrent=restart;return true;}
 bool reset(float pitch=.4724f,int note=60,float velocity=0){if(note<0||note>127||!std::isfinite(pitch)||!std::isfinite(velocity)||velocity<0||velocity>1)return false;glide_.reset(pitch);velocity_.reset(velocity);lastNote=note;cachedBend_=0;beginFrame();return true;}
 bool seedRandom(uint32_t a,uint32_t b,float scale=1.f/2147483648.f){return random_.seed(a,b,scale);}
 bool seedPitch(float pitch){return glide_.reset(pitch);}
 bool setExternalStart(float pitch){return glide_.setExternalStart(pitch);}
 void beginFrame(){packed=0;for(auto&t:trigger)t=0;}
 bool apply(const MonoTransition&e){return apply(e,e.drift);}
 bool apply(const MonoTransition&e,float drift){
  return applyTransition(e,drift,0);
 }
 // Generated Step pitches may extend two octaves below MIDI key zero.
 bool applyArp(int note,int velocity,int packedTrigger,float step,int shape,float drift=0){
  if(velocity==0&&packedTrigger==113){if(note< -24||note>127)return false;packed=0x71;for(auto&t:trigger)t=2;return true;} /* silent chord start/expiry: release marked 0x71 */
  if(velocity==0?packedTrigger!=112:packedTrigger!=6&&packedTrigger!=7&&packedTrigger!=8)return false;
  MonoTransition event{};
  event.note=note;event.velocity=velocity;event.glideStep=step;event.shape=shape;
  for(int group=0;group<3;group++)event.trigger[group]=(packedTrigger>>group)&1;
  return applyTransition(event,drift,-24);
 }
 private:
 bool applyTransition(const MonoTransition&e,float drift,int minimumNote){
  if(e.note<minimumNote||e.note>127||e.velocity<0||e.velocity>127||!std::isfinite(drift)||!std::isfinite(e.glideStep)||e.glideStep<0||e.glideStep>1)return false;
  if(e.velocity==0){packed=0x70;for(auto&t:trigger)t=2;return true;}
  bool restart=e.glideStep!=0&&(restartFromCurrent?e.note!=lastNote:glide_.progress()==0);
  if(!glide_.applyEvent((float(e.note)+drift)*(1.f/127.f),e.glideStep,e.shape!=0,restart,restartFromCurrent))return false;
  if(e.glideStep==0||restart)lastNote=e.note;
  velocity_.setTargetFromMidi(e.velocity,false);random_.noteOn();
  for(int i=0;i<3;i++){trigger[i]=e.trigger[i];packed+=e.trigger[i]*(1<<i);}return true;
 }
 public:
 // Native compares raw wheel to the cached scaled offset (not cached raw).
 MidiControlFrame processWheel(float envelopeAttackOrigin,float wheel,float up,float down,float tuning=0,float fine=0,const MicroTuning* scale=nullptr){if(wheel!=cachedBend_)cachedBend_=wheel*(wheel>0?up:down);return process(envelopeAttackOrigin,cachedBend_,tuning,fine,scale);}
 MidiControlFrame process(float envelopeAttackOrigin,float bend=0,float transpose=0,float fine=0,const MicroTuning* scale=nullptr){
  MidiControlFrame out;out.pitch=glide_.process();out.pitch+=bend;out.pitch+=transpose;if(scale&&!scale->map(out.pitch,out.pitch))out.pitch=std::numeric_limits<float>::quiet_NaN();out.pitch+=fine;
  if(packed!=0&&envelopeAttackOrigin==0)velocity_.snapToTarget();
  out.keyFollow=out.pitch-.4724f;out.randomBipolar=random_.bipolar();out.randomUnipolar=random_.unipolar();out.velocity=velocity_.process();out.inverseVelocity=velocity_.inverse();out.packedTrigger=packed;for(int i=0;i<3;i++)out.trigger[i]=trigger[i];return out;
 }
 bool settled()const{return glide_.progress()==0&&std::abs(velocity_.current()-velocity_.target())<.0001f;}
 float progress()const{return glide_.progress();}float currentPitch()const{return glide_.current();}
};
}



namespace spirebridge {
struct GraphOscillator {
 int type=0;int wave=0;float wtMix=0;bool preciseClassicPrimary=false,dynamicWtMix=false,dynamicWave=false;bool keyFollow=true,inverted=false; // Classic0,Noise1,FM2,AMSync3,SawPWM4,HardFM5,Vowel6;scoped unison1..9
 bool enabled=false;float mix=.25f,morph=0,pulseWidth=.5f,detune=0,density=.5f,stereoWidth=0,pan=.5f,send=0;
 double semitones=0;int count=1,octaveMode=0;
 float phase=0,analog=0; // raw Spire OSC Phase / Ana knobs, used when VoiceGraphSettings::nativePhase
};
struct GraphFilter {bool enabled=false;float cutoff=.5f,resonance=0;int mode=0,type=3;}; // type: 1 Perfecto, 2 Acido, 3 Infecto, 4 Scorpio, 5 Combo, 6 Shaper (when enabled)
struct VoiceGraphSettings {
 GraphOscillator oscillators[4];GraphFilter filters[2];EnvelopeSettings amplitude;
 EqualizerSettings equalizer;float gain=1,volume=.5f,filterBalance=1;int filterRouting=0;float filterKeytrack=.5f;float velocityResponse=.5f;bool filterLink=false,boost=false;
 // nativePhase: measured Spire NoteOn phase policy; false keeps the legacy diagnostic reset to0.
 bool drift=false,nativePhase=false,polyManyVoices=false,externalPost=false,antiClick=false;
 VoiceGraphSettings(){equalizer.active=false;}
};
// Parameter-driven diagnostic graph, NOT a complete Spire preset backend.
// Classic groups / scoped Noise / Sin FM and AM-Sync -> routed filters (families1..6) -> amplitude -> optional EQ/output.
// Pre-gain is explicitly diagnostic. Owner supplies MIDI/phase/matrix control state;
// Recovered selected sources require48k and explicit owner state;coherent phase uses callback clock and shared live references;prepared selected/primary waves shared by engine. Fixed/free/pool starts use shared perOSC ownership.
// Its selected-source matrix allows measured ENV/velocity/key/constant routes only. Bare Noise
// requires chord0; NoiseWT uses recovered unison/phase ownership. INV signs selected gains; Ana resolves fixed/free/pool starts. Coherent references are shared across voices/roles; FM/HardFM mode1 keeps running. Shared FX are external.
// Construct off audio thread (analytic table initialization). Calls are serialized
// by the owner: configure/note events must not race render. No runtime allocation.
inline bool usesSelectedOwner(const GraphOscillator&o){return o.type>=2||(o.type==1&&(o.wtMix>0||o.dynamicWtMix||o.dynamicWave))||(o.type==0&&(o.wtMix>0||o.preciseClassicPrimary||o.dynamicWtMix||o.dynamicWave));}
inline bool fixedSineMatrixSourceAllowed(int source){return source<0||(source>=4&&source<=11)||(source>=12&&source<=21)||source==29||source==30||source==31;}
inline bool fixedSineMatrixAllowed(const VoiceGraphSettings&s,const PreparedMatrix&m){
 // A newly loaded route cannot borrow an unprepared primary/WT reader on RT.
 for(int i=0;i<4;i++){const auto&o=s.oscillators[i];if(!o.enabled)continue;bool active=false;for(int j=0;j<m.count(9+10*i);j++){const auto&r=m.routes(9+10*i)[j];active=active||r.amount!=0||r.velocity!=0||r.depthCount!=0;}bool waveRoute=false;for(int j=0;j<m.count(224+i);j++){const auto&r=m.routes(224+i)[j];waveRoute=waveRoute||r.amount!=0||r.velocity!=0||r.depthCount!=0;}if(waveRoute&&!o.dynamicWave)return false;if(active&&((o.type==1&&!usesSelectedOwner(o))||(o.type==0&&!usesSelectedOwner(o))||((o.type==0||o.type==3)&&o.wtMix>=1&&!o.dynamicWtMix)))return false;}

 for(int i=0;i<4;i++)if(m.sourceUsage(i)&&s.oscillators[i].enabled&&!usesSelectedOwner(s.oscillators[i]))return false;
 bool fm=false;for(const auto&o:s.oscillators)fm=fm||(o.enabled&&usesSelectedOwner(o));if(!fm)return true;
 for(int t=1;t<230;t++){int count=m.count(t);if(!count)continue;bool target=t==215||t==216||t==222||t==223||(t>=217&&t<=220)||(t>=1&&t<=4)||(s.externalPost&&((t>=145&&t<=154)||(t>=110&&t<=144)))||t==221||t==228||t==229||(t>=45&&t<=49);for(int e=0;e<4;e++)target=target||(t>=50+8*e&&t<=55+8*e);for(int i=0;i<4;i++)target=target||(t>=82+7*i&&t<=86+7*i);
  for(int i=0;i<4;i++)if(s.oscillators[i].enabled&&usesSelectedOwner(s.oscillators[i])){int base=10*i;target=target||t==224+i||t==1+i||t==5+base||t==6+base||t==7+base||t==8+base||t==9+base||t==10+base||t==11+base||t==12+base||t==13+base||t==14+base;}
  { /* Stage 8 (Retrowave/factory banks vs Native): a route into a silent oscillator (mix 0 or muted) has no reader even if used as a
      modulation source (it supplies zero); its stored destination routes need no DSP binding. */
   int owner=-1;for(int i=0;i<4;i++){const int b=10*i;if(t==1+i||t==224+i||(t>=5+b&&t<=14+b))owner=i;}
   if(owner>=0&&!s.oscillators[owner].enabled)continue;}
  for(int j=0;j<count;j++){const auto&r=m.routes(t)[j];if(r.amount==0&&r.velocity==0&&r.depthCount==0)continue; // inert preset routes need no DSP binding
   auto sourceAllowed=[&](int raw){return fixedSineMatrixSourceAllowed(raw)||(raw>=22&&raw<=23&&((t>=50&&t<=79&&(t-50)%8<6)||t==221))||(raw==24&&(t==215||t==216||(s.externalPost&&t>=110&&t<=154)||(t>=5&&t<=49)||(t>=82&&t<=107&&(t-82)%7<=4)||(t>=217&&t<=220)||(t>=224&&t<=227)||(t>=50&&t<=79&&(t-50)%8<6)||t==221||t==222||t==223))||(raw>=22&&raw<=24&&t>=1&&t<=4)||(raw>=22&&raw<=23&&((s.externalPost&&t>=110&&t<=154)||(t>=215&&t<=220)||(t>=5&&t<=49)||(t>=224&&t<=227)||(t>=82&&t<=107&&(t-82)%7<=4)||t==222||t==223))||(raw>=22&&raw<=24&&t==228)||(raw>=22&&raw<=24&&(t==229||(t>=82&&t<=103&&(t-82)%7==0)))||((raw>=22&&raw<=24)&&((t==145&&s.externalPost)||(t>=5&&t<=35&&t%10==5)))||(raw>=25&&raw<=28&&((t>=1&&t<=4)||t==221||t==228||t==229||t==215||t==216||(t>=217&&t<=220)||t==222||t==223||(s.externalPost&&t>=110&&t<=154)||(t>=50&&t<=79&&(t-50)%8<6)||(t>=82&&t<=107&&(t-82)%7<=4)||(t>=224&&t<=227)||(t>=5&&t<=49)))||(raw>=0&&raw<4&&(t==215||t==216||t==222||t==223||(t>=1&&t<=49)||(t>=50&&t<=81)||(t>=82&&t<=108)||(t>=224&&t<=227)||(t>=217&&t<=220)||t==221||t==228||t==229||(s.externalPost&&((t>=145&&t<=154)||(t>=110&&t<=144)))));};if(!target||!sourceAllowed(r.source))return false;for(int d=0;d<r.depthCount;d++)if(!sourceAllowed(r.depth[d].source1)||!sourceAllowed(r.depth[d].source2))return false;}
 }return true;
}
// active is the published callback gate (including the block where release ends), not just final ENV stage.
struct VoiceRenderState {bool active=true,fresh=true;float attackOrigin=0;unsigned sourceMask=15;};
class VoiceGraph {
 NoiseWT noiseWT_[4];float selectedWidth_[4]{};Vowel vowel_[4];HardFM hard_[4];SawPWM saw_[4][9];ClassicSelected classicSelected_[4][9];AMSyncSine am_[4][9];FixedSineFM fm_[4][9];NativeUnisonLayout selectedLayout_[4];FMAmountSmoother fmAmount_[4];bool hasFM_=false;const VoiceRenderState*ownerState_=nullptr;PreparedWaves*preparedWaves_=nullptr;
 ClassicGroup oscillators[4];NoiseOscillator noise_[4];bool noisePending_[4]{};float noiseL_[4][256]{},noiseR_[4][256]{};FilterRouting routing;Envelope amplitude;Equalizer equalizer;MasterOutput master;
 VoiceGraphSettings settings;double sr=48000;int note=-1;bool valid=false,applyPost_=true;
 // Native-smoothed controls (parameter_smoother.h): per OSC level/pan/send, filter balance, volume.
 // configure() sets them immediately (chunk-load smoothing is unmeasured); setters below ramp.
 float trackedCutoff_[256]{};float waveOffset_[4]{};int requestedWave_[4]{};
 bool filterControlDirty_[2]{};
 ParameterSmoother levelS[4],panS[4],sendS[4],morphS[4],widthS[4],wtMixS[4],cutoffS[2],resonanceS[2],balanceS,volumeS;
 void resetSmoothers(){for(int i=0;i<4;i++){const auto&o=settings.oscillators[i];levelS[i].reset(oscillatorLevel(o.mix),float(sr));panS[i].reset(o.pan,float(sr));sendS[i].reset(o.send,float(sr));morphS[i].reset(o.morph,float(sr));widthS[i].reset(o.pulseWidth,float(sr));wtMixS[i].reset(o.wtMix,float(sr));}for(int i=0;i<2;i++){filterControlDirty_[i]=false;cutoffS[i].reset(settings.filters[i].cutoff,float(sr));resonanceS[i].reset(settings.filters[i].resonance,float(sr));}balanceS.reset(settings.filterBalance,float(sr));volumeS.reset(settings.volume,float(sr));}
 // Optional per-sample matrix (native vector-clamped 0x2de180): smoothed buffer is the base, routes add,
 // result clamped0..1. Raw targets: OSC i mix 1+i, CtrlA 6+10i, CtrlB 7+10i, pan 13+10i, send 14+10i;
 // filter cutoff 45/47, resonance 46/48, balance 49, volume 145 (matrix_target_ids.h). Sources are
 // supplied by the owner for each render call (frames must match, <=256).
 bool controlled=false;const MidiControlFrame*controlFrames=nullptr;const float*controlEnvelope=nullptr;const PitchLookup*controlLookup=nullptr;float controlElapsed=0;
 const PreparedMatrix*matrix=nullptr;float modulated[30][256]{},scratch[256]{};
 // Pitch routes (vector unclamped in 0x344470): OSC i raw target 5+10i (curve 1) and osc_all_pt 228 add
 // to the normalized pitch; pitch = 127*(frame.pitch + osc + all) + OSC semitone offset, clamped at 0.
 // PitchLookup now uses the recovered native generator; full graph/wave/state parity remains separate.
 float zeros[256]{},pitchMod[5][256]{};const float*pitchRoute[5]{};
 const float*modulate(const float*base,int target,int slot,int n,const MatrixSources*sources){if(!matrix||!sources||sources->frames!=n)return base;int count=matrix->count(target);if(!count)return base;
  return evaluateModulationVectorPrepared(base,modulated[slot],scratch,256,matrix_curve_type[target],matrix->routes(target),count,*sources,true)?modulated[slot]:base;}
 PhasePool ownPools[4];PhasePool*pools[4]{&ownPools[0],&ownPools[1],&ownPools[2],&ownPools[3]};
 bool tune(int n){
  for(int i=0;i<4;i++){auto&s=settings.oscillators[i];if(!s.enabled||s.type!=0||usesSelectedOwner(s))continue;
   double hz=440*std::pow(2.,(double(n)-69+s.semitones)/12.);
   if(!oscillators[i].configure(hz,s.morph,s.pulseWidth,s.count,s.detune,s.density,s.stereoWidth,s.octaveMode,sr))return false;
  }return true;
 }
 public:
 // Explicit cold-preset source-parameter contract; call off RT, before callbacks.
 // WT Mix starts at24Hz; CtrlA/B retain240Hz. A WT Mix jump >=.5 selects240Hz in setTarget.
 // Measured constructor buffers (including mixed OSC->pitch/effect routes),2026-11-20.
 bool prepareNativeSourceStartup(){for(const auto&o:settings.oscillators)if(o.enabled&&(o.type==0||o.type==3)&&o.wtMix>=1&&!o.dynamicWtMix)return false;
  for(int i=0;i<4;i++){const auto&o=settings.oscillators[i];morphS[i].reset(0,float(sr),240);widthS[i].reset(i==0?.491314799f:0.f,float(sr),240);wtMixS[i].reset(0,float(sr),24);morphS[i].setTarget(o.morph);widthS[i].setTarget(o.pulseWidth);wtMixS[i].setTarget(o.wtMix);}return true;}
 // Preset load that changes one source's model or unison voice count. prepareAlternateSource() runs off RT and prepares the
 // target family objects of that index beside the active ones (the active family is never touched; same family requires
 // the same wave). switchToAlternateSource() runs at a block boundary: no allocation, control smoothers continue (Native).
 GraphOscillator alternate_[4];bool alternateReady_[4]{};
 bool prepareAlternateSource(int i,const GraphOscillator&o,PreparedWaves*waves){
  if(!valid||i<0||i>=4||!waves||!o.enabled||o.type<0||o.type>6||!usesSelectedOwner(o)||o.wave<0||o.wave>48||o.count<1||o.count>9||o.octaveMode<0||o.octaveMode>17)return false;
  const auto&c=settings.oscillators[i];if(!c.enabled||!usesSelectedOwner(c))return false;const bool mix=o.wtMix<1||o.dynamicWtMix;
  if(o.type==c.type){if(o.wave!=c.wave||o.dynamicWtMix!=c.dynamicWtMix||o.dynamicWave!=c.dynamicWave||o.preciseClassicPrimary!=c.preciseClassicPrimary)return false;}
  else if(typeWave_[i][o.type]==o.wave&&typeMix_[i][o.type]==mix){if(o.dynamicWave)return false;} // returning model: objects kept
  else{if(o.dynamicWave)return false;if(!waves->prepare(o.wave)||!waves->preparePrimary())return false;typeWave_[i][o.type]=o.wave;typeMix_[i][o.type]=mix;
   if(o.type==5&&(!waves->prepare(o.wave==48?0:o.wave+1)||(o.wave>0&&!waves->prepare(o.wave-1))))return false;
   if(o.type==1&&!noiseWT_[i].prepare(*waves->get(o.wave),settings.antiClick,float(sr)))return false;
   if(o.type==6&&!vowel_[i].prepare(*waves->get(o.wave),*waves->primary(),settings.antiClick,float(sr)))return false;
   if(o.type==5&&!hard_[i].prepare(*waves->get(o.wave),*waves->get(o.wave==48?0:o.wave+1),o.wave?waves->get(o.wave-1):nullptr,o.wave?nullptr:waves->primary(),settings.antiClick,float(sr)))return false;
   for(int j=0;j<9;j++){
    if(o.type==0&&!classicSelected_[i][j].prepare(*waves->get(o.wave),mix?waves->primary():nullptr,settings.antiClick,float(sr)))return false;
    if(o.type==4&&!saw_[i][j].prepare(*waves->get(o.wave),*waves->primary(),settings.antiClick,float(sr)))return false;
    if(o.type==3&&!am_[i][j].bindWave((o.wave!=0||mix)?waves->get(o.wave):nullptr,settings.antiClick,mix?waves->primary():nullptr))return false;
    if(o.type==2&&!fm_[i][j].bindWave(waves->get(o.wave),settings.antiClick))return false;}}
  NativeUnisonLayout probe;if(!probe.configure(o.count,float(o.semitones),o.detune,o.density,o.stereoWidth,o.octaveMode))return false;
  alternate_[i]=o;alternateReady_[i]=true;return true;}
 // Per OSC and model: wave (and primary-mix flag) its objects were last prepared for (-1 never). A model the source
 // returns to keeps its frozen objects (Native resumes them; native_unison_slot_scan.cpp, LIVE_OSC_2026-11-15.md).
 int typeWave_[4][7]{{-1,-1,-1,-1,-1,-1,-1},{-1,-1,-1,-1,-1,-1,-1},{-1,-1,-1,-1,-1,-1,-1},{-1,-1,-1,-1,-1,-1,-1}};bool typeMix_[4][7]{};
 const GraphOscillator*alternateSource(int i)const{return i>=0&&i<4&&alternateReady_[i]?&alternate_[i]:nullptr;}
 void setOscillatorAnalog(int i,float a){if(i>=0&&i<4)settings.oscillators[i].analog=a;}
 bool switchToAlternateSource(int i){if(!valid||i<0||i>=4||!alternateReady_[i])return false;const GraphOscillator previous=settings.oscillators[i];settings.oscillators[i]=alternate_[i];
  // Unison count increase within the same model (measured FM, LIVE_OSC_2026-11-15.md): newly used slots start at phase 0
  // with slot 0's smoothed pitch; Native keeps unused slots at phase 0 and does not run them.
  if(previous.type==alternate_[i].type&&alternate_[i].type==2)for(int j=previous.count;j<alternate_[i].count;j++)if(!fm_[i][j].startUnisonSlot(fm_[i][0])){valid=false;return false;}alternateReady_[i]=false;const auto&o=settings.oscillators[i];
  if(!selectedLayout_[i].configure(o.count,float(o.semitones),o.detune,o.density,o.stereoWidth,o.octaveMode)){valid=false;return false;}hasFM_=true;
  // Native keeps the source control smoothers running and retargets them (a cold start was measured and rejected, as were
  // phase restart and carry-over; PRESET_MODEL_2026-11-15.md).
  morphS[i].setTarget(o.morph);widthS[i].setTarget(o.pulseWidth);wtMixS[i].setTarget(o.wtMix);return true;}
 // Prepared-but-dormant source (configured enabled off RT, then parked): skipped by note-on and render until enabled.
 void setAntiClick(bool a){settings.antiClick=a;noiseWTAnti(a);}
 void noiseWTAnti(bool a){for(int i=0;i<4;i++){noiseWT_[i].setAntiClick(a);vowel_[i].setAntiClick(a);hard_[i].setAntiClick(a);for(int j=0;j<9;j++){saw_[i][j].setAntiClick(a);classicSelected_[i][j].setAntiClick(a);am_[i][j].setAntiClick(a);fm_[i][j].setAntiClick(a);}}}
 void setPolyManyVoices(bool many){settings.polyManyVoices=many;}
 // Only a source configured enabled (objects prepared off RT) can be switched back on.
 bool setSourceEnabled(int i,bool on){if(!valid||i<0||i>=4||(on&&!sourcePrepared_[i]))return false;settings.oscillators[i].enabled=on;return true;}
 bool sourcePrepared_[4]{};
 // Stage 7: a source that was silent at load (mix 0 or muted, so never prepared) brought in live. Two phases like the other
 // structural edits: prepareDormantSource() off the audio thread prepares only objects the render does not touch while the
 // source is disabled; enableDormantSource() on the audio thread (no allocation) switches it on with its current live values.
 GraphOscillator dormant_[4]{};bool dormantReady_[4]{};
 bool prepareDormantSource(int i,const GraphOscillator&o,PreparedWaves*waves){
  if(!valid||i<0||i>=4||!waves||sourcePrepared_[i]||settings.oscillators[i].enabled||!o.enabled)return false;
  if(o.type<0||o.type>6||o.wave<0||o.wave>48||!usesSelectedOwner(o)||!settings.nativePhase||o.count<1||o.count>9||o.octaveMode<0||o.octaveMode>17)return false;
  if(o.dynamicWave){for(int id=o.wave;id<=48;id++)if(!waves->prepare(id))return false;if(o.type==5&&(!waves->prepare(0)||(o.wave>0&&!waves->prepare(o.wave-1))))return false;}
  if(!waves->prepare(o.wave))return false;
  if((o.type==0&&(o.wtMix<1||o.dynamicWtMix))||(o.type==3&&(o.wtMix<1||o.dynamicWtMix))||o.type==4||o.type==6||(o.type==5&&o.wave==0))if(!waves->preparePrimary())return false;
  if(o.type==5&&(!waves->prepare(o.wave==48?0:o.wave+1)||(o.wave>0&&!waves->prepare(o.wave-1))))return false;
  for(float v:{o.wtMix,o.mix,o.morph,o.pulseWidth,o.detune,o.density,o.stereoWidth,o.pan,o.send})if(!std::isfinite(v)||v<0||v>1)return false;
  if(!std::isfinite(o.phase)||o.phase<0||o.phase>1||!std::isfinite(o.analog)||o.analog<0||o.analog>1||!std::isfinite(o.semitones)||o.semitones< -96||o.semitones>96)return false;
  const float rate=float(sr);if(!fmAmount_[i].prepare(rate))return false;fmAmount_[i].reset();for(int t=0;t<7;t++)typeWave_[i][t]=-1;typeWave_[i][o.type]=o.wave;typeMix_[i][o.type]=o.wtMix<1||o.dynamicWtMix;
  if(!selectedLayout_[i].configure(o.count,float(o.semitones),o.detune,o.density,o.stereoWidth,o.octaveMode))return false;
  if(o.type==1&&(o.wtMix>0||o.dynamicWtMix||o.dynamicWave)&&!noiseWT_[i].prepare(*waves->get(o.wave),settings.antiClick,rate))return false;
  if(o.type==6&&!vowel_[i].prepare(*waves->get(o.wave),*waves->primary(),settings.antiClick,rate))return false;
  if(o.type==5&&!hard_[i].prepare(*waves->get(o.wave),*waves->get(o.wave==48?0:o.wave+1),o.wave?waves->get(o.wave-1):nullptr,o.wave?nullptr:waves->primary(),settings.antiClick,rate))return false;
  for(int j=0;j<9;j++){
   if(!am_[i][j].prepareColdState()||!am_[i][j].prepare(rate,settings.antiClick)||!fm_[i][j].prepareColdState()||!fm_[i][j].prepare(rate,settings.antiClick))return false;
   if(o.type==0&&!classicSelected_[i][j].prepare(*waves->get(o.wave),(o.wtMix<1||o.dynamicWtMix)?waves->primary():nullptr,settings.antiClick,rate))return false;
   if(o.type==4&&!saw_[i][j].prepare(*waves->get(o.wave),*waves->primary(),settings.antiClick,rate))return false;
   if(!am_[i][j].bindWave(o.type==3&&(o.wave!=0||o.dynamicWave||(o.wtMix<1||o.dynamicWtMix))?waves->get(o.wave):nullptr,settings.antiClick,o.type==3&&(o.wtMix<1||o.dynamicWtMix)?waves->primary():nullptr))return false;
   if(!fm_[i][j].bindWave(o.type==2?waves->get(o.wave):nullptr,settings.antiClick))return false;
  }
  dormant_[i]=o;dormantReady_[i]=true;return true;
 }
 bool dormantReady(int i)const{return i>=0&&i<4&&dormantReady_[i];}
 // Audio thread. Model fields from the prepared oscillator; live controls (mixer, shape, tuning, unison spread, phase knobs)
 // keep the edited level.
 bool enableDormantSource(int i){
  if(!valid||i<0||i>=4||!dormantReady_[i]||sourcePrepared_[i])return false;
  const GraphOscillator&c=settings.oscillators[i];GraphOscillator o=dormant_[i];
  o.mix=c.mix; /* the only field kept current for an unprepared source (setMixer); everything else from the prepared model */
  o.enabled=true;settings.oscillators[i]=o;sourcePrepared_[i]=true;dormantReady_[i]=false;requestedWave_[i]=o.wave;waveOffset_[i]=0;hasFM_=true;
  /* Measured (source_enable_probe): pan/send sit on the preset values; shape smoothers start cold, as for a source that never sounded. */
  panS[i].reset(o.pan,float(sr));sendS[i].reset(o.send,float(sr));coldStartSource(i);return true;
 }
 // Preset load enabling a source that never sounded: Native starts its control smoothers cold (as at plugin load).
 bool coldStartSource(int i){if(i<0||i>=4)return false;const auto&o=settings.oscillators[i];morphS[i].reset(0,float(sr),240);widthS[i].reset(i==0?.491314799f:0.f,float(sr),240);wtMixS[i].reset(0,float(sr),24);morphS[i].setTarget(o.morph);widthS[i].setTarget(o.pulseWidth);wtMixS[i].setTarget(o.wtMix);return true;}
 void advanceSourceSmoothers(int frames,unsigned mask=15){for(int i=0;i<4;i++)if(mask&(1u<<i)){morphS[i].process(frames,float(sr));widthS[i].process(frames,float(sr));wtMixS[i].process(frames,float(sr));}}
 void advanceMixerSmoothers(int frames){balanceS.process(frames,float(sr));for(int i=0;i<4;i++){levelS[i].process(frames,float(sr));panS[i].process(frames,float(sr));sendS[i].process(frames,float(sr));}}
 void advanceFilterSmoothers(int frames){for(int i=0;i<2;i++){filterControlDirty_[i]=filterControlDirty_[i]||cutoffS[i].state()!=0||resonanceS[i].state()!=0;cutoffS[i].process(frames,float(sr));resonanceS[i].process(frames,float(sr));}}
 const float*oscillatorSource(int osc)const{return osc>=0&&osc<4?(settings.oscillators[osc].enabled?noiseL_[osc]:zeros):nullptr;}
 float waveOffset(int osc)const{return osc>=0&&osc<4?waveOffset_[osc]:0;}
 int requestedWave(int osc)const{return osc>=0&&osc<4?requestedWave_[osc]:-1;}
 bool configure(const VoiceGraphSettings&s,double sampleRate=48000,PreparedWaves*waves=nullptr){valid=false;hasFM_=false;
  if(!std::isfinite(s.velocityResponse)||s.velocityResponse<0||s.velocityResponse>1)return false;
  if(!std::isfinite(s.filterKeytrack)||s.filterKeytrack<0||s.filterKeytrack>1)return false;
  if(!std::isfinite(sampleRate)||sampleRate<44100||sampleRate>192000||!std::isfinite(s.gain)||s.gain<0||s.gain>4)return false;
  for(const auto&o:s.oscillators){
   if(o.enabled&&o.type==0&&!usesSelectedOwner(o)&&o.inverted)return false;
   if(o.enabled&&(o.type<0||o.type>6))return false;
   if(o.enabled&&usesSelectedOwner(o)){hasFM_=true;if(!s.nativePhase)return false;}
   if(o.enabled&&(o.wave<0||o.wave>48))return false;
   if(o.enabled&&o.dynamicWave){if(!waves)return false;for(int id=o.wave;id<=48;id++)if(!waves->prepare(id))return false;if(o.type==5&&(!waves->prepare(0)||(o.wave>0&&!waves->prepare(o.wave-1))))return false;}
   if(o.enabled&&usesSelectedOwner(o)&&(o.wave!=0||o.type==1||o.type==0||o.type==2||o.type==4||o.type==5||o.type==6||(o.type==3&&(o.wtMix<1||o.dynamicWtMix||o.dynamicWave)))&&(!waves||!waves->prepare(o.wave)))return false;
   if(o.enabled&&(o.type==0&&usesSelectedOwner(o)&&(o.wtMix<1||o.dynamicWtMix)||o.type==3&&(o.wtMix<1||o.dynamicWtMix)||o.type==4||o.type==6)&&(!waves||!waves->preparePrimary()))return false;
   if(o.enabled&&o.type==5&&(!waves->prepare(o.wave==48?0:o.wave+1)||(o.wave>0&&!waves->prepare(o.wave-1))||(o.wave==0&&!waves->preparePrimary())))return false;
   for(float v:{o.wtMix,o.mix,o.morph,o.pulseWidth,o.detune,o.density,o.stereoWidth,o.pan,o.send})if(!std::isfinite(v)||v<0||v>1)return false;
   if(!std::isfinite(o.phase)||o.phase<0||o.phase>1||!std::isfinite(o.analog)||o.analog<0||o.analog>1)return false;
   if(!std::isfinite(o.semitones)||o.semitones< -96||o.semitones>96||o.count<1||o.count>9||o.octaveMode<0||o.octaveMode>17)return false;
  }
  if(!amplitude.configure(s.amplitude,float(sampleRate))||!equalizer.configure(s.equalizer,float(sampleRate))||!master.configure(s.volume,s.boost))return false;
  RoutedFilter f[2];for(int i=0;i<2;i++){f[i].type=s.filters[i].enabled?s.filters[i].type:0;f[i].mode=s.filters[i].mode;f[i].cutoff=s.filters[i].cutoff;f[i].resonance=s.filters[i].resonance;}
  if(!routing.configure(f[0],f[1],s.filterRouting,s.filterBalance,float(sampleRate)))return false;
  for(auto&osc:noise_)if(!osc.configure(float(sampleRate)))return false;
  for(int i=0;i<4;i++){
   const auto&o=s.oscillators[i];if(!fmAmount_[i].prepare(float(sampleRate)))return false;fmAmount_[i].reset();for(int t=0;t<7;t++)typeWave_[i][t]=-1;if(o.enabled&&usesSelectedOwner(o)){typeWave_[i][o.type]=o.wave;typeMix_[i][o.type]=o.wtMix<1||o.dynamicWtMix;}
   if(o.enabled&&usesSelectedOwner(o)&&!selectedLayout_[i].configure(o.count,float(o.semitones),o.detune,o.density,o.stereoWidth,o.octaveMode))return false;
   if(o.enabled&&o.type==1&&(o.wtMix>0||o.dynamicWtMix||o.dynamicWave)&&!noiseWT_[i].prepare(*waves->get(o.wave),s.antiClick,float(sampleRate)))return false;
   if(o.enabled&&o.type==6&&!vowel_[i].prepare(*waves->get(o.wave),*waves->primary(),s.antiClick,float(sampleRate)))return false;
   if(o.enabled&&o.type==5&&!hard_[i].prepare(*waves->get(o.wave),*waves->get(o.wave==48?0:o.wave+1),o.wave?waves->get(o.wave-1):nullptr,o.wave?nullptr:waves->primary(),s.antiClick,float(sampleRate)))return false;
   for(int j=0;j<9;j++){
    if(!am_[i][j].prepareColdState()||!am_[i][j].prepare(float(sampleRate),s.antiClick)||!fm_[i][j].prepareColdState()||!fm_[i][j].prepare(float(sampleRate),s.antiClick))return false;
    if(o.enabled&&o.type==0&&usesSelectedOwner(o)&&!classicSelected_[i][j].prepare(*waves->get(o.wave),(o.wtMix<1||o.dynamicWtMix)?waves->primary():nullptr,s.antiClick,float(sampleRate)))return false;
    if(o.enabled&&o.type==4&&!saw_[i][j].prepare(*waves->get(o.wave),*waves->primary(),s.antiClick,float(sampleRate)))return false;
    if(!am_[i][j].bindWave(o.enabled&&o.type==3&&(o.wave!=0||o.dynamicWave||(o.wtMix<1||o.dynamicWtMix))?waves->get(o.wave):nullptr,s.antiClick,o.enabled&&o.type==3&&(o.wtMix<1||o.dynamicWtMix)?waves->primary():nullptr))return false;
    if(!fm_[i][j].bindWave(o.enabled&&o.type==2?waves->get(o.wave):nullptr,s.antiClick))return false;
   }
  }
  for(int i=0;i<4;i++){waveOffset_[i]=0;requestedWave_[i]=s.oscillators[i].wave;sourcePrepared_[i]=s.oscillators[i].enabled;}settings=s;preparedWaves_=waves;if(matrix&&!allowsMatrix(*matrix))return false;applyPost_=!s.externalPost;sr=sampleRate;resetSmoothers();if(note>=0&&!tune(note))return false;valid=true;return true;
 }
 // elapsedSeconds: owner-provided raw NoteOn clock interval (native OSC cfg+0x1e0), used by Coherent phase mode.
 bool noteOn(int n,bool resetPhase=true,float elapsedSeconds=0){if(!valid||n<0||n>127)return false;
  if(!tune(n)){valid=false;return false;}note=n;
  if(resetPhase){for(int i=0;i<4;i++)if(settings.oscillators[i].enabled){const auto&o=settings.oscillators[i];if(usesSelectedOwner(o)){auto phase=mapPhaseKnob(o.phase,o.count,settings.polyManyVoices,o.analog);if(phase.mode==PhaseStartMode::Fixed)for(int j=0;j<o.count;j++){float raw=fixedPhaseStart(phase.base,j,o.count);bool ok=o.type==1?noiseWT_[i].reset(raw,j):o.type==0?classicSelected_[i][j].reset(raw):o.type==2?fm_[i][j].reset(raw):o.type==4?saw_[i][j].reset(raw):o.type==5?hard_[i].reset(raw,j):o.type==6?vowel_[i].reset(raw,j):am_[i][j].reset(raw);if(!ok)return false;}}else if(o.type==1){if(!settings.nativePhase)noise_[i].reset();noisePending_[i]=true;}else if(settings.nativePhase)oscillators[i].startPhase(o.phase,settings.polyManyVoices,*pools[i],o.analog,elapsedSeconds);else oscillators[i].resetPhase(0);}}
  amplitude.noteOn();return true;
 }
 // Immediate raw Spire tuning controls; smoothing/phase policy remain external.
 bool setOscillatorTuning(int index,float octave,float coarse,float fine){if(!valid||index<0||index>=4)return false;float semitones;if(!oscillatorTuning(octave,coarse,fine,semitones))return false;settings.oscillators[index].semitones=semitones;if(note>=0&&!tune(note)){valid=false;return false;}return true;}
 void noteOff(){amplitude.noteOff();}
 void reset(){amplitude.reset();routing.reset();equalizer.reset();for(auto&o:oscillators)o.resetPhase(0);for(int i=0;i<4;i++){noise_[i].reset();noisePending_[i]=false;fmAmount_[i].reset();const auto&o=settings.oscillators[i];if(o.enabled&&o.type==1&&(o.wtMix>0||o.dynamicWtMix||o.dynamicWave))noiseWT_[i].prepare(*preparedWaves_->get(o.wave),settings.antiClick,float(sr));if(o.enabled&&o.type==6)vowel_[i].prepare(*preparedWaves_->get(o.wave),*preparedWaves_->primary(),settings.antiClick,float(sr));if(o.enabled&&o.type==5)hard_[i].prepare(*preparedWaves_->get(o.wave),*preparedWaves_->get(o.wave==48?0:o.wave+1),o.wave?preparedWaves_->get(o.wave-1):nullptr,o.wave?nullptr:preparedWaves_->primary(),settings.antiClick,float(sr));for(int j=0;j<9;j++){fm_[i][j].prepareColdState();fm_[i][j].prepare(float(sr),settings.antiClick);fm_[i][j].bindWave(o.enabled&&o.type==2?preparedWaves_->get(o.wave):nullptr,settings.antiClick);am_[i][j].prepareColdState();am_[i][j].prepare(float(sr),settings.antiClick);am_[i][j].bindWave(o.enabled&&o.type==3&&(o.wave!=0||o.dynamicWave||(o.wtMix<1||o.dynamicWtMix))?preparedWaves_->get(o.wave):nullptr,settings.antiClick,o.enabled&&o.type==3&&(o.wtMix<1||o.dynamicWtMix)?preparedWaves_->primary():nullptr);if(o.enabled&&o.type==4)saw_[i][j].prepare(*preparedWaves_->get(o.wave),*preparedWaves_->primary(),settings.antiClick,float(sr));if(o.enabled&&o.type==0&&usesSelectedOwner(o))classicSelected_[i][j].prepare(*preparedWaves_->get(o.wave),(o.wtMix<1||o.dynamicWtMix)?preparedWaves_->primary():nullptr,settings.antiClick,float(sr));}}note=-1;}
 // Smoothed mixer controls: ramp like native (targets are raw knobs; level target = oscillatorLevel).
 bool setMixer(int index,float mix,float pan,float send){if(index<0||index>=4)return false;for(float v:{mix,pan,send})if(!std::isfinite(v)||v<0||v>1)return false;auto&o=settings.oscillators[index];o.mix=mix;o.pan=pan;o.send=send;levelS[index].setTarget(oscillatorLevel(mix));panS[index].setTarget(pan);sendS[index].setTarget(send);return true;}
 // Smoothed CtrlA (morph) / CtrlB (pulse width) of one OSC; applied per sample to all unison voices.
 // Model addresses remain owned by PreparedWaves for the engine lifetime.
 bool canSelectPreparedWave(int index,int id)const{
  if(!valid||index<0||index>=4||id<0||id>48||!preparedWaves_||!preparedWaves_->get(id))return false;
  const auto&o=settings.oscillators[index];if(!o.enabled||!usesSelectedOwner(o))return false;
  if(o.type==3&&o.wave==0&&o.wtMix>=1&&!o.dynamicWtMix&&!o.dynamicWave)return false;
  if(o.dynamicWave)for(int k=id;k<=48;k++)if(!preparedWaves_->get(k))return false;
  return o.type!=5||(preparedWaves_->get(id==48?0:id+1)&&(id?preparedWaves_->get(id-1)!=nullptr:preparedWaves_->primary()!=nullptr));
 }
 bool selectPreparedWave(int index,int id){
  if(!canSelectPreparedWave(index,id))return false;
  auto&o=settings.oscillators[index];const auto&wave=*preparedWaves_->get(id);bool ok=true;
  if(o.type==1)ok=noiseWT_[index].selectWave(wave);
  else if(o.type==6)ok=vowel_[index].selectWave(wave);
  else if(o.type==5)ok=hard_[index].selectWave(wave,*preparedWaves_->get(id==48?0:id+1),id?preparedWaves_->get(id-1):nullptr,id?nullptr:preparedWaves_->primary());
  else for(int j=0;j<9;j++)ok=ok&&(o.type==0?classicSelected_[index][j].selectWave(wave):o.type==2?fm_[index][j].selectWave(wave):o.type==4?saw_[index][j].selectWave(wave):am_[index][j].selectWave(wave));
  if(ok){o.wave=id;requestedWave_[index]=id;}return ok;
 }
 // No resource preparation on RT: only already-bound selected-source graphs.
 bool canSetWaveMix(int index,float value)const{
  if(!valid||index<0||index>=4||!std::isfinite(value)||value<0||value>1)return false;
  const auto&o=settings.oscillators[index];
  return o.enabled&&usesSelectedOwner(o)&&((o.type!=0&&o.type!=3)||o.dynamicWtMix||o.wtMix<1);
 }
 bool setWaveMix(int index,float value){
  if(!canSetWaveMix(index,value))return false;
  auto&o=settings.oscillators[index];o.dynamicWtMix=true;o.wtMix=value;wtMixS[index].setTarget(value);return true;
 }
 bool setUnisonControls(int index,float detune,float density,float width){
  if(!valid||index<0||index>=4)return false;
  for(float value:{detune,density,width})if(!std::isfinite(value)||value<0||value>1)return false;
  auto&o=settings.oscillators[index];o.detune=detune;o.density=density;o.stereoWidth=width;
  if(o.enabled&&o.type==0&&!usesSelectedOwner(o))oscillators[index].setUnison(detune,density,width);
  return true;
 }
 bool setShape(int index,float morph,float pulseWidth){if(index<0||index>=4||!std::isfinite(morph)||!std::isfinite(pulseWidth)||morph<0||morph>1||pulseWidth<0||pulseWidth>1)return false;auto&o=settings.oscillators[index];o.morph=morph;o.pulseWidth=pulseWidth;morphS[index].setTarget(morph);widthS[index].setTarget(pulseWidth);return true;}
 // Smoothed filter cutoff/resonance (native smoothers node13/node14), per-sample coefficients.
 bool setFilter(int index,float cutoff,float resonance){if(index<0||index>1||!std::isfinite(cutoff)||!std::isfinite(resonance)||cutoff<0||cutoff>1||resonance<0||resonance>1)return false;settings.filters[index].cutoff=cutoff;settings.filters[index].resonance=resonance;cutoffS[index].setTarget(cutoff);resonanceS[index].setTarget(resonance);return true;}
 bool setVelocityResponse(float v){if(!std::isfinite(v)||v<0||v>1)return false;settings.velocityResponse=v;return true;}
 // Preset-load filter type/mode switch: reconfigures routing in place (states kept), smoothers continue.
 bool setFilterChoice(int index,int type,int mode){if(!valid||index<0||index>1||type<0||type>6||mode<0)return false;
  RoutedFilter r[2];for(int i=0;i<2;i++){r[i].type=settings.filters[i].enabled?settings.filters[i].type:0;r[i].mode=settings.filters[i].mode;r[i].cutoff=settings.filters[i].cutoff;r[i].resonance=settings.filters[i].resonance;}r[index].type=type;r[index].mode=mode;
  const bool bypass=r[0].type!=4&&r[0].mode>=4;
  if(!bypass)for(const auto&f:r)if(f.type&&f.mode>((f.type==1||f.type==2||f.type==4||f.type==5)?5:f.type==6?1:3))return false;
  if(!routing.configure(r[0],r[1],settings.filterRouting,settings.filterBalance,float(sr))){valid=false;return false;}
  auto&f=settings.filters[index];f.enabled=type!=0;f.type=type;f.mode=mode;return true;}

 // Preset-load graph switches (no allocation): filter key tracking/link/routing, OSC key follow and phase knob.
 bool setFilterKeytrack(float v){if(!valid||!std::isfinite(v)||v<0||v>1)return false;settings.filterKeytrack=v;filterControlDirty_[0]=filterControlDirty_[1]=true;return true;}
 bool setFilterLink(bool on){if(!valid)return false;settings.filterLink=on;filterControlDirty_[1]=true;return true;}
 bool setFilterRouting(int route){if(!valid||(route!=0&&route!=1))return false;settings.filterRouting=route;return setFilterChoice(0,settings.filters[0].enabled?settings.filters[0].type:0,settings.filters[0].mode);}
 bool setOscillatorKey(int index,bool follow){if(!valid||index<0||index>=4)return false;settings.oscillators[index].keyFollow=follow;return true;}
 bool setOscillatorPhase(int index,float knob){if(!valid||index<0||index>=4||!std::isfinite(knob)||knob<0||knob>1)return false;settings.oscillators[index].phase=knob;return true;}
 // OSC invert (public 41+19i): the selected-owner layout applies the sign every block.
 bool setOscillatorInvert(int index,bool inverted){if(!valid||index<0||index>=4)return false;const auto&o=settings.oscillators[index];if(o.enabled&&!usesSelectedOwner(o))return false;settings.oscillators[index].inverted=inverted;return true;}
 bool setFilterBalance(float v){if(!std::isfinite(v)||v<0||v>1)return false;settings.filterBalance=v;balanceS.setTarget(v);return true;}
 bool setVolume(float v){if(!std::isfinite(v)||v<0||v>1)return false;settings.volume=v;volumeS.setTarget(v);return true;}
 // Bind a compiled matrix shared by all voices (nullptr disables). The owner recompiles it on the
 // control side (MatrixRefreshSchedule) and must not race render.
 bool allowsMatrix(const PreparedMatrix&m)const{return fixedSineMatrixAllowed(settings,m);}
 bool bindMatrix(const PreparedMatrix*m){if(m&&m->valid()&&!allowsMatrix(*m))return false;matrix=m&&m->valid()?m:nullptr;return true;}
 // Router-driven render (frames<=256): per sample, control[f].trigger[0]==1 applies the native OSC
 // phase start (common OSC reads trigger group 0, work/general/osc_trigger), pitch = control[f].pitch*127
 // plus each OSC's semitone offset through the shared PitchLookup, amplitude = envelope[f] (router ENV1).
 // elapsedSeconds feeds Coherent phase mode only. Returns false without rendering on invalid input.
 bool renderControlled(float*stereo,int frames,const MidiControlFrame*control,const float*envelope,const PitchLookup&lookup,const MatrixSources*sources=nullptr,float elapsedSeconds=0,const VoiceRenderState*ownerState=nullptr){
  if((hasFM_&&!ownerState)||!valid||!stereo||!control||!envelope||frames<=0||frames>256||lookup.sampleRate()==0)return false;
  if(note<0){if(!tune(60))return false;note=60;} // layout/levels; pitch then follows the router per sample
  ownerState_=ownerState;controlled=true;controlFrames=control;controlEnvelope=envelope;controlLookup=&lookup;controlElapsed=elapsedSeconds;
  render(stereo,frames,sources);controlled=false;ownerState_=nullptr;return valid;}
 // sources: per-block matrix sources for exactly `frames` samples (frames<=256) or nullptr.
 void render(float*stereo,int frames,const MatrixSources*sources=nullptr){if(!stereo||frames<=0)return;if(hasFM_&&!controlled){for(int i=0;i<2*frames;i++)stereo[i]=0;return;}if(sources&&(frames>256||sources->frames!=frames))sources=nullptr;
  for(int start=0;start<frames;start+=256){int n=frames-start<256?frames-start:256;float rate=float(sr);routing.beginBlock(n);
   MatrixSources localSources;float previousSource[4][256];if(sources){localSources=*sources;for(int i=0;i<4;i++){std::copy_n(oscillatorSource(i),n,previousSource[i]);localSources.channel[i]=previousSource[i];}sources=&localSources;}
   const float*level[4],*pan[4],*send[4],*morph[4],*width[4],*wtMix[4];bool shaping[4];
   for(int i=0;i<5;i++)pitchRoute[i]=nullptr;
   if(controlled&&matrix&&sources&&matrix->count(228)&&evaluateModulationVectorPrepared(zeros,pitchMod[4],scratch,256,matrix_curve_type[228],matrix->routes(228),matrix->count(228),*sources,false))pitchRoute[4]=pitchMod[4];
   auto prepareSource=[&](int i){
    bool idle=morphS[i].state()==0&&widthS[i].state()==0;
     const float*m0=morphS[i].process(n,rate),*w0=widthS[i].process(n,rate);morph[i]=modulate(m0,6+10*i,12+i,n,sources);width[i]=modulate(w0,7+10*i,16+i,n,sources);wtMix[i]=modulate(wtMixS[i].process(n,rate),9+10*i,26+i,n,sources);shaping[i]=!idle||morph[i]!=m0||width[i]!=w0;
    int pitchTarget=5+10*i;if(controlled&&matrix&&sources&&matrix->count(pitchTarget)&&evaluateModulationVectorPrepared(zeros,pitchMod[i],scratch,256,matrix_curve_type[pitchTarget],matrix->routes(pitchTarget),matrix->count(pitchTarget),*sources,false))pitchRoute[i]=pitchMod[i];
    const auto&o=settings.oscillators[i];bool selected=usesSelectedOwner(o),routes=matrix&&sources&&sources->frames==n;if(!controlled||!o.enabled||(o.type!=0&&!selected))return;int base=10+10*i;
    if(!selected&&(!routes||(!matrix->count(base)&&!matrix->count(base+1)&&!matrix->count(base+2))))return;float d=o.detune,q=o.density,w=o.stereoWidth;
    if(routes){if(matrix->count(base))evaluateModulationScalar(o.detune,matrix_curve_type[base],matrix->routes(base),matrix->count(base),*sources,d);if(matrix->count(base+1))evaluateModulationScalar(o.density,matrix_curve_type[base+1],matrix->routes(base+1),matrix->count(base+1),*sources,q);if(matrix->count(base+2))evaluateModulationScalar(o.stereoWidth,matrix_curve_type[base+2],matrix->routes(base+2),matrix->count(base+2),*sources,w);}
    if(selected){selectedWidth_[i]=w;if(!selectedLayout_[i].configure(o.count,float(o.semitones),d,q,w,o.octaveMode))valid=false;if(o.inverted)for(auto&u:selectedLayout_[i].voices){u.left=-u.left;u.right=-u.right;}}else oscillators[i].setUnison(d,q,w);
   };
   for(int i=0;i<4;i++){if(sources&&i>0)localSources.channel[i-1]=oscillatorSource(i-1);if(ownerState_&&!(ownerState_->sourceMask&(1u<<i)))continue;prepareSource(i);const auto&o=settings.oscillators[i];if(!o.enabled)continue;
    if(valid&&note>=0&&o.type==1&&!usesSelectedOwner(o)){
    float pitch[256];int trigger[256]{};float phaseBase=mapPhaseKnob(o.phase,1,settings.polyManyVoices,0).base,w=o.stereoWidth,d=o.detune,q=o.density;
    if(matrix&&sources&&sources->frames==n){int target=8+10*i;float out;
     if(matrix->count(target)&&evaluateModulationScalar(phaseBase,matrix_curve_type[target],matrix->routes(target),matrix->count(target),*sources,out))phaseBase=out;
     target=10+10*i;if(matrix->count(target)&&evaluateModulationScalar(d,matrix_curve_type[target],matrix->routes(target),matrix->count(target),*sources,out))d=out;
     target=11+10*i;if(matrix->count(target)&&evaluateModulationScalar(q,matrix_curve_type[target],matrix->routes(target),matrix->count(target),*sources,out))q=out;
     target=12+10*i;if(matrix->count(target)&&evaluateModulationScalar(w,matrix_curve_type[target],matrix->routes(target),matrix->count(target),*sources,out))w=out;}
    for(int k=0;k<n;k++){pitch[k]=controlled?controlFrames[start+k].pitch:float(note)/127.f;if(pitchRoute[i])pitch[k]+=pitchRoute[i][k];if(pitchRoute[4])pitch[k]+=pitchRoute[4][k];trigger[k]=controlled?controlFrames[start+k].trigger[0]:int(k==0&&noisePending_[i]);}
    // Native Noise uses the first common unison pitch offset for key-follow;
    // WTmix0 still has one stereo noise stream, not n summed random sources.
    float tuning=float(o.semitones);if(o.count>1){UnisonLayout layout;if(!layout.configure(o.count,d,q,w,o.octaveMode)){valid=false;continue;}tuning=tuning+layout.voices[0].semitones;}
    bool invalidPitch[256];const bool*invalidPitchView=nullptr;
    if(o.keyFollow&&matrix&&sources&&std::any_of(sources->exceptionalLfo.begin(),sources->exceptionalLfo.end(),[](const bool*p){return p!=nullptr;})){bool any=false;for(int k=0;k<n;k++){
     invalidPitch[k]=modulationExceptionalAt(matrix->routes(5+10*i),matrix->count(5+10*i),*sources,k)||modulationExceptionalAt(matrix->routes(228),matrix->count(228),*sources,k);any|=invalidPitch[k];}
     if(any)invalidPitchView=invalidPitch;}
    if(!noise_[i].process(noiseL_[i],noiseR_[i],n,phaseBase,w,morph[i],width[i],pitch,tuning,o.keyFollow,o.morph>.5f,trigger,invalidPitchView))valid=false;
    noisePending_[i]=false;continue;
    }
    if(!usesSelectedOwner(o))continue;
    for(int k=0;k<n;k++)noiseL_[i][k]=noiseR_[i][k]=0;
    if(!valid||!ownerState_->active)continue;
    if(o.dynamicWave){float offset=0;int t=224+i;if(matrix&&sources&&matrix->count(t)&&!evaluateModulationScalar(0,matrix_curve_type[t],matrix->routes(t),matrix->count(t),*sources,offset,true)){valid=false;continue;}int id=std::min(48,o.wave+int(offset*48.f));waveOffset_[i]=offset;requestedWave_[i]=id;const auto*desired=preparedWaves_->get(id);if(!desired){valid=false;continue;}bool selected=true;
     if(o.type==1)selected=noiseWT_[i].selectWave(*desired);else if(o.type==6)selected=vowel_[i].selectWave(*desired);else if(o.type==5)selected=hard_[i].selectWave(*desired,*preparedWaves_->get(id==48?0:id+1),id?preparedWaves_->get(id-1):nullptr,id?nullptr:preparedWaves_->primary());else for(int j=0;j<9;j++)selected=selected&&(o.type==0?classicSelected_[i][j].selectWave(*desired):o.type==2?fm_[i][j].selectWave(*desired):o.type==4?saw_[i][j].selectWave(*desired):am_[i][j].selectWave(*desired));if(!selected){valid=false;continue;}}
    float pitch[256],amount[256],values[256];int triggers[256];bool invalidPitch[256];const bool*invalidPitchView=nullptr;
    for(int k=0;k<n;k++){const auto&c=controlFrames[start+k];pitch[k]=oscillatorPitchInput(c.pitch,o.keyFollow);if(pitchRoute[i])pitch[k]+=pitchRoute[i][k];if(pitchRoute[4])pitch[k]+=pitchRoute[4][k];triggers[k]=c.trigger[0];amount[k]=morph[i][k];}
    if(matrix&&sources&&std::any_of(sources->exceptionalLfo.begin(),sources->exceptionalLfo.end(),[](const bool*p){return p!=nullptr;})){bool any=false;for(int k=0;k<n;k++){
     invalidPitch[k]=modulationExceptionalAt(matrix->routes(5+10*i),matrix->count(5+10*i),*sources,k)||modulationExceptionalAt(matrix->routes(228),matrix->count(228),*sources,k);any|=invalidPitch[k];}
     if(any)invalidPitchView=invalidPitch;}
    auto mapped=mapPhaseKnob(o.phase,o.count,settings.polyManyVoices,o.analog);
    // Native mode comes from the raw knob; only the start/base and free override
    // use the callback scalar matrix value (not a second raw-knob conversion).
    if(matrix&&sources){int target=8+10*i;if(matrix->count(target)){float out;if(!evaluateModulationScalar(mapped.base,matrix_curve_type[target],matrix->routes(target),matrix->count(target),*sources,out)){valid=false;continue;}mapped.base=out;mapped.mode=resolvePhaseStart(mapped.nativeMode,out,o.count,settings.polyManyVoices);}}
    OscillatorPhaseInput phase{mapped.mode,mapped.base,0,o.count,pools[i],ownerState_->fresh,settings.antiClick,controlElapsed};
    if(o.type==1){if(!noiseWT_[i].renderBlock(pitch,amount,width[i],o.wtMix,triggers,n,selectedLayout_[i],phase,*controlLookup,selectedWidth_[i],o.keyFollow,o.morph>.5f,noiseL_[i],noiseR_[i],wtMix[i],invalidPitchView))valid=false;continue;}
    if(o.type==6){if(!vowel_[i].renderBlock(pitch,amount,width[i],o.wtMix,triggers,n,selectedLayout_[i],phase,*controlLookup,noiseL_[i],noiseR_[i],wtMix[i],invalidPitchView))valid=false;continue;}
    if(o.type==5){if(!hard_[i].renderBlock(pitch,amount,width[i],o.wtMix,triggers,n,selectedLayout_[i],phase,*controlLookup,ownerState_->attackOrigin,noiseL_[i],noiseR_[i],wtMix[i],invalidPitchView))valid=false;continue;}
    // Native347420 advances the shared FM CtrlA smoother once per unison slot.
    for(int j=0;j<o.count;j++){if(o.type==0&&!classicSelected_[i][j].usePrimary(o.wtMix<1||(matrix&&matrix->count(9+10*i)))){valid=false;break;}if(o.type==2)for(int k=0;k<n;k++)amount[k]=fmAmount_[i].process(morph[i][k],triggers[k],ownerState_->attackOrigin);phase.slot=j;const auto&u=selectedLayout_[i].voices[j];bool ok=o.type==0?classicSelected_[i][j].renderBlock(pitch,amount,width[i],u.tuning,o.wtMix,triggers,n,phase,*controlLookup,values,!(o.wtMix==0&&o.morph==0&&(!matrix||(!matrix->count(6+10*i)&&!matrix->count(9+10*i)))),(o.wtMix==1&&(!matrix||!matrix->count(9+10*i)))?nullptr:wtMix[i],invalidPitchView):o.type==2?fm_[i][j].renderBlock(pitch,amount,width[i],u.tuning,o.wtMix,triggers,n,phase,*controlLookup,values,wtMix[i],invalidPitchView):o.type==4?saw_[i][j].renderBlock(pitch,amount,width[i],u.tuning,o.wtMix,triggers,n,phase,*controlLookup,values,wtMix[i],invalidPitchView):am_[i][j].renderBlock(pitch,amount,width[i],u.tuning,o.wtMix,triggers,n,phase,*controlLookup,values,wtMix[i],invalidPitchView);
     if(!ok){valid=false;break;}for(int k=0;k<n;k++){float left=values[k]*u.left,right=values[k]*u.right;noiseL_[i][k]=noiseL_[i][k]+left;noiseR_[i][k]=noiseR_[i][k]+right;}
    }
   }


   if(ownerState_&&ownerState_->sourceMask!=15){std::fill_n(stereo+2*start,2*n,0.f);continue;}
   if(sources)for(int i=0;i<4;i++)localSources.channel[i]=oscillatorSource(i);
   for(int i=0;i<4;i++){level[i]=modulate(levelS[i].process(n,rate),1+i,i,n,sources);pan[i]=modulate(panS[i].process(n,rate),13+10*i,4+i,n,sources);send[i]=modulate(sendS[i].process(n,rate),14+10*i,8+i,n,sources);}
   const float*cutoff[2],*resonance[2];bool filtering[2];for(int i=0;i<2;i++){filtering[i]=filterControlDirty_[i]||cutoffS[i].state()!=0||resonanceS[i].state()!=0;const float*c0=cutoffS[i].process(n,rate),*r0=resonanceS[i].process(n,rate);if(i==0&&settings.filterKeytrack!=.5f){float coefficient=settings.filterKeytrack*2.1333339f+-1.066667f;for(int k=0;k<n;k++){float pitch=controlled?controlFrames[start+k].pitch:float(note)*(1.f/127.f);float key=pitch+-.4724f;key=key*coefficient;trackedCutoff_[k]=std::clamp(c0[k]+key,0.f,1.f);}c0=trackedCutoff_;filtering[i]=true;}cutoff[i]=modulate(c0,45+2*i,20+i,n,sources);resonance[i]=modulate(r0,46+2*i,22+i,n,sources);if(cutoff[i]!=c0||resonance[i]!=r0)filtering[i]=true;}
   const float*balance=modulate(balanceS.process(n,rate),49,24,n,sources),*volume=modulate(volumeS.process(n,rate),145,25,n,sources);

   /* Fast path (bit-identical: same operations per sample): every enabled source already rendered into its block buffers,
      both filters Bypass (setControls is a no-op there), no per-voice post. */
   bool fast=valid&&controlled&&note>=0&&!applyPost_&&routing.bothBypassed()&&!settings.filterLink;
   int active=0;const float*srcL[4],*srcR[4],*srcLevel[4],*srcPan[4],*srcSend[4];
   for(int i=0;i<4&&fast;i++){const auto&o=settings.oscillators[i];if(!o.enabled)continue;if(!(usesSelectedOwner(o)||o.type==1)){fast=false;break;}
    srcL[active]=noiseL_[i];srcR[active]=noiseR_[i];srcLevel[active]=level[i];srcPan[active]=pan[i];srcSend[active]=send[i];active++;}
   if(fast){const float gainKnob=settings.gain;const bool velocity=settings.velocityResponse!=.5f;const float velocityAmount=settings.velocityResponse*2.f-1.f;
    const int route=routing.routeValue();float bal=routing.balanceValue();const float*env=controlEnvelope+start;const MidiControlFrame*frame=controlFrames+start;float*out=stereo+2*start;
    /* Same per-sample operations as mixOscillator/FilterRouting bypass, written as branch-free passes over the block. */
    alignas(16) float b1l[256],b1r[256],b2l[256],b2r[256],balk[256];
    for(int k=0;k<n;k++)b1l[k]=b1r[k]=b2l[k]=b2r[k]=0;
    for(int j=0;j<active;j++){const float*L=srcL[j],*R=srcR[j],*lv=srcLevel[j],*pn=srcPan[j],*sd=srcSend[j];int k0=0;
#if defined(__SSE2__)
     /* SSE2 lanes: identical IEEE operations per sample; an out-of-range control (also NaN/inf) leaves the buses unchanged. */
     {const __m128 zero=_mm_setzero_ps(),one=_mm_set1_ps(1.f),two=_mm_set1_ps(2.f);
      for(;k0+4<=n;k0+=4){const __m128 level=_mm_loadu_ps(lv+k0),panv=_mm_loadu_ps(pn+k0),sendv=_mm_loadu_ps(sd+k0);
       const __m128 ok=_mm_and_ps(_mm_and_ps(_mm_and_ps(_mm_cmpge_ps(level,zero),_mm_cmple_ps(level,one)),_mm_and_ps(_mm_cmpge_ps(panv,zero),_mm_cmple_ps(panv,one))),_mm_and_ps(_mm_cmpge_ps(sendv,zero),_mm_cmple_ps(sendv,one)));
       const __m128 p=_mm_add_ps(panv,panv);const __m128 l=_mm_mul_ps(_mm_min_ps(_mm_sub_ps(two,p),one),_mm_mul_ps(_mm_loadu_ps(L+k0),level)),r=_mm_mul_ps(_mm_min_ps(p,one),_mm_mul_ps(_mm_loadu_ps(R+k0),level));
       const __m128 sv=_mm_add_ps(sendv,sendv),ga=_mm_min_ps(_mm_sub_ps(two,sv),one),z=_mm_min_ps(sv,one);
       auto blend=[&](float*dst,__m128 add){const __m128 old=_mm_load_ps(dst);_mm_store_ps(dst,_mm_or_ps(_mm_and_ps(ok,add),_mm_andnot_ps(ok,old)));};
       blend(b1l+k0,_mm_add_ps(_mm_mul_ps(ga,l),_mm_load_ps(b1l+k0)));blend(b1r+k0,_mm_add_ps(_mm_mul_ps(ga,r),_mm_load_ps(b1r+k0)));
       blend(b2l+k0,_mm_add_ps(_mm_mul_ps(z,l),_mm_load_ps(b2l+k0)));blend(b2r+k0,_mm_add_ps(_mm_mul_ps(z,r),_mm_load_ps(b2r+k0)));}}
#endif
     for(int k=k0;k<n;k++){const float level=lv[k],panv=pn[k],sendv=sd[k];
      const bool ok=std::isfinite(level)&&level>=0&&level<=1&&std::isfinite(panv)&&panv>=0&&panv<=1&&std::isfinite(sendv)&&sendv>=0&&sendv<=1;
      float p=panv+panv;float l=std::min(2.f-p,1.f)*(L[k]*level),r=std::min(p,1.f)*(R[k]*level);
      float sv=sendv+sendv,ga=std::min(2.f-sv,1.f),z=std::min(sv,1.f);
      const float n1l=ga*l+b1l[k],n1r=ga*r+b1r[k],n2l=z*l+b2l[k],n2r=z*r+b2r[k];
      b1l[k]=ok?n1l:b1l[k];b1r[k]=ok?n1r:b1r[k];b2l[k]=ok?n2l:b2l[k];b2r[k]=ok?n2r:b2r[k];}}
    for(int k=0;k<n;k++){const float bk=balance[k];if(std::isfinite(bk)&&bk>=0&&bk<=1)bal=bk;balk[k]=bal;}
    for(int k=0;k<n;k++){const float bv=balk[k];float a=b1l[k],c=b1r[k],d=b2l[k],e=b2r[k];if(route==0){d=a+d;e=c+e;}a=(1-bv)*a;c=(1-bv)*c;d*=bv;e*=bv;routing.recordSecondOutput(k,d,e);float l=d+a,r=e+c;
     float gain=env[k]*gainKnob;l*=gain;r*=gain;b1l[k]=l;b1r[k]=r;}
    if(velocity)for(int k=0;k<n;k++){float response=velocityAmount>0?(1.f-velocityAmount)+velocityAmount*frame[k].velocity:(velocityAmount+1.f)-velocityAmount*frame[k].inverseVelocity;b1l[k]*=response;b1r[k]*=response;}
    for(int k=0;k<n;k++){out[2*k]=b1l[k];out[2*k+1]=b1r[k];}
    routing.setBalance(bal);
   }else
   for(int k=0;k<n;k++){float l=0,r=0;
    if(valid){FilterBuses buses;float env;
     if(controlled){const auto&c=controlFrames[start+k];env=controlEnvelope[start+k];
      for(int i=0;i<4;i++)if(settings.oscillators[i].enabled&&settings.oscillators[i].type==0&&!usesSelectedOwner(settings.oscillators[i])){float normalized=c.pitch;if(pitchRoute[i])normalized+=pitchRoute[i][k];if(pitchRoute[4])normalized+=pitchRoute[4][k];float semitone=normalized*127.f+float(settings.oscillators[i].semitones);oscillators[i].setPitch(semitone<0?0:semitone,*controlLookup);
       if(c.trigger[0]==1&&settings.nativePhase)oscillators[i].startPhase(settings.oscillators[i].phase,settings.polyManyVoices,*pools[i],settings.oscillators[i].analog,controlElapsed);}}
     else env=amplitude.process();
     if(note>=0){for(int i=0;i<4;i++)if(settings.oscillators[i].enabled){float pair[2];if(usesSelectedOwner(settings.oscillators[i])||settings.oscillators[i].type==1){pair[0]=noiseL_[i][k];pair[1]=noiseR_[i][k];}else{if(shaping[i])oscillators[i].setShape(morph[i][k],width[i][k]);oscillators[i].render(pair,1);}mixOscillator(buses,pair[0],pair[1],level[i][k],pan[i][k],send[i][k]);}}
     for(int i=0;i<2;i++)if(filtering[i]||(i==1&&settings.filterLink)){float cut=cutoff[i][k];if(i==1&&settings.filterLink){cut=cut+cut;cut=cutoff[0][k]+cut;cut=cut+-1.f;cut=std::clamp(cut,0.f,1.f);}routing.setControls(i,cut,resonance[i][k]);}routing.setBalance(balance[k]);routing.process(buses,l,r,controlled?controlFrames[start+k].trigger[1]:0,controlled&&ownerState_&&ownerState_->attackOrigin==0,k);
     float gain=env*settings.gain;l*=gain;r*=gain;if(controlled&&settings.velocityResponse!=.5f){float amount=settings.velocityResponse*2.f-1.f;const auto&c=controlFrames[start+k];float response=amount>0?(1.f-amount)+amount*c.velocity:(amount+1.f)-amount*c.inverseVelocity;l*=response;r*=response;}if(applyPost_){equalizer.process(l,r);master.setVolume(volume[k]);master.process(l,r);}
    }
    stereo[(start+k)*2]=l;stereo[(start+k)*2+1]=r;
   }
   for(bool&dirty:filterControlDirty_)dirty=false;
  }
 }
 // Share one PhasePool per oscillator across all voices of a polyphonic owner (native layout).
 // Pointers must outlive this graph; call off the audio thread. nullptr restores own pools.
 void bindPhasePools(PhasePool*const*four){for(int i=0;i<4;i++)pools[i]=four&&four[i]?four[i]:&ownPools[i];}
 float oscillatorPhaseRaw(int index,int j)const{return index>=0&&index<4?oscillators[index].phaseRaw(j):0;}
 // Owner disables per-voice EQ/Master when it supplies one post-sum shared chain.
 void setPostProcessing(bool enabled){applyPost_=enabled;settings.externalPost=!enabled;}
 bool configured()const{return valid;}
};
}



namespace spirebridge {
// Maps the implemented STATIC diagnostic graph controls. Success is NOT a
// whole-preset compatibility verdict: matrix, voice/phase policies, velocity,
// arpeggiator, other effects and smoothing must be handled by the caller.
// Raw source phase is retained explicitly, never silently treated as a reset rule.
struct GraphControlMapping {
 VoiceGraphSettings settings;
 float sourcePhase[4]{};
 int rejectedParameter=-1;
 const char* reason="not decoded";
};
inline bool decodeGraphControls(const float*p,int count,GraphControlMapping&out,bool externalPost=false,bool nativeSourceStartup=false){
 GraphControlMapping result;bool hasFM=false;
 auto fail=[&](int id,const char*why){out=GraphControlMapping{};out.rejectedParameter=id;out.reason=why;return false;};
 if(!p||(count!=714&&count!=parameter::parameter_count))return fail(-1,"unknown parameter array schema");
 for(int i=0;i<count;i++)if(!std::isfinite(p[i])||p[i]<0||p[i]>1)return fail(i,"invalid normalized value");
 auto flag=[](float v){return int(v*1.99f)!=0;};
 auto choice=[](float v){return int(v*999.98999f);};
 result.settings.externalPost=externalPost;result.settings.drift=flag(p[parameter::drift]);result.settings.velocityResponse=p[parameter::velocity];
 PreparedMatrix controlMatrix;if(!controlMatrix.compile(p,count))return fail(controlMatrix.rejectedParameter(),controlMatrix.reason());
 for(int i=0;i<4;i++)nativeSourceStartup=nativeSourceStartup||controlMatrix.sourceUsage(i)==2;
 for(int i=0;i<4;i++){
  int b=parameter::osc1_type+i*19;auto&o=result.settings.oscillators[i];
  /* Stage 8 (factory presets vs Native): any Mix knob above 0 enables the source, even inside the 0..0.03 dead zone where its level is 0;
     Mix exactly 0 keeps it disabled (disabled_osc_sources: level routes do not enable it). */
  o.mix=p[parameter::mix_osc1+i];o.enabled=std::isfinite(o.mix)&&o.mix>0&&!(count>parameter::osc1_mute+i&&flag(p[parameter::osc1_mute+i]));result.sourcePhase[i]=p[b+6]; // OSC mute 438..441: silent like Native
  // Inactive sources are not turned on merely to inspect their stored controls.
  if(!o.enabled)continue;
  // Cold constructor WTmix0->target ramp needs prepared primary/full Noise readers.
  o.dynamicWtMix=nativeSourceStartup;
  for(int j=0;j<controlMatrix.count(9+10*i);j++){const auto&r=controlMatrix.routes(9+10*i)[j];o.dynamicWtMix=o.dynamicWtMix||r.amount!=0||r.velocity!=0||r.depthCount!=0;}
  for(int j=0;j<controlMatrix.count(224+i);j++){const auto&r=controlMatrix.routes(224+i)[j];o.dynamicWave=o.dynamicWave||r.amount!=0||r.velocity!=0||r.depthCount!=0;}
  o.type=choice(p[b]);if(o.type!=0&&o.type!=1&&o.type!=2&&o.type!=3&&o.type!=4&&o.type!=5&&o.type!=6)return fail(b,"oscillator family is not implemented in this graph");
  o.preciseClassicPrimary=o.type==0;
  o.analog=p[b+15];o.inverted=flag(p[b+16]); // Bare Noise ignores these; selected sources use phase policy and signed gains.
  o.keyFollow=flag(p[b+17]);
  o.wtMix=p[b+8];if(usesSelectedOwner(o)){hasFM=true;o.wave=choice(p[b+7]);if(o.wave>48)return fail(b+7,"wave id outside measured range");}
  o.phase=p[b+6];
  float tune;if(!oscillatorTuning(p[b+1],p[b+2],p[b+3],tune))return fail(b+1,"invalid tuning");o.semitones=tune;
  o.morph=p[b+4];o.pulseWidth=p[b+5];o.detune=p[b+9];o.stereoWidth=p[b+10];o.count=choice(p[b+11])+1;o.octaveMode=choice(p[b+12]);o.density=p[b+13];o.pan=p[b+14];o.send=p[b+18];

  if(o.count>9)return fail(b+11,"unsupported unison count");if(o.octaveMode>17)return fail(b+12,"unsupported unison chord");
 }
 if(hasFM&&!fixedSineMatrixAllowed(result.settings,controlMatrix))return fail(-1,"recovered oscillator matrix source/destination is not implemented in this scope");
 result.settings.filterLink=flag(p[parameter::flt_link]);result.settings.filterKeytrack=p[parameter::flt_keytrack];
 const bool schedulerBypass=choice(p[parameter::flt1_type])!=4&&choice(p[parameter::flt1_mode])>=4;
 for(int i=0;i<2;i++){
  int b=parameter::flt1_type+i*4;int type=choice(p[b]);auto&f=result.settings.filters[i];
  if(type!=0&&type!=1&&type!=2&&type!=3&&type!=4&&type!=5&&type!=6)return fail(b,"filter family is not implemented");
  f.enabled=type!=0;f.type=type;f.mode=choice(p[b+1]);f.cutoff=p[b+2];f.resonance=p[b+3];
  if(f.enabled&&!schedulerBypass&&f.mode>((type==1||type==2||type==4||type==5)?5:type==6?1:3))return fail(b+1,"filter mode is not implemented");
 }
 result.settings.filterRouting=flag(p[parameter::flt_rout]);result.settings.filterBalance=p[parameter::flt_balance];
 auto&e=result.settings.amplitude;
 e.attack=p[parameter::env1_att];e.decay=p[parameter::env1_dec];e.sustain=p[parameter::env1_sus];e.slopeTime=p[parameter::env1_slt];e.slopeLevel=p[parameter::env1_sll];e.release=p[parameter::env1_rel];
 e.attackCurve=int(p[parameter::env1_att_crv]*2.99f);e.decayCurve=int(p[parameter::env1_dec_crv]*2.99f);e.slopeCurve=int(p[parameter::env1_slp_crv]*2.99f);e.releaseCurve=int(p[parameter::env1_rel_crv]*2.99f);
 if(!externalPost&&flag(p[parameter::warm]))return fail(parameter::warm,"Warm requires the shared post-sum chain");
 if(!externalPost&&flag(p[parameter::soft]))return fail(parameter::soft,"Soft requires the shared post-sum chain");
 auto&q=result.settings.equalizer;q.active=flag(p[parameter::eq_power]);
 for(int i=0;i<3;i++){q.frequency[i]=p[parameter::eq_low_frq+i*3];q.q[i]=p[parameter::eq_low_Q+i*3];q.gain[i]=p[parameter::eq_low_lev+i*3];}
 result.settings.volume=p[parameter::volume];result.settings.boost=flag(p[parameter::boost]);
 result.reason=externalPost?"voice controls mapped; SharedPostChain required; whole-preset support unassessed":"static diagnostic controls mapped; whole-preset support unassessed";out=result;return true;
}
}



// ---- voice_engine.h ----

// ---- realtime_floating_point.h ----

#include <cstdint>
#if defined(__SSE__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 1)
#include <xmmintrin.h>
#endif
namespace spirebridge {
// Native x86 callbacks enable FTZ (not DAZ). Keep audio-tail arithmetic cheap
// without changing the caller's floating-point environment after the callback.
class ScopedRealtimeFloatingPoint {
#if defined(__SSE__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 1)
 unsigned saved_;
#elif defined(__aarch64__)
 uint64_t saved_;
#endif
 public:
 ScopedRealtimeFloatingPoint() noexcept {
#if defined(__SSE__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 1)
  saved_=_mm_getcsr();_mm_setcsr(saved_|0x8000u);
#elif defined(__aarch64__)
  asm volatile("mrs %0, fpcr":"=r"(saved_));uint64_t value=saved_|(uint64_t(1)<<24);asm volatile("msr fpcr, %0"::"r"(value));
#endif
 }
 ~ScopedRealtimeFloatingPoint() noexcept {
#if defined(__SSE__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 1)
  _mm_setcsr(saved_);
#elif defined(__aarch64__)
  asm volatile("msr fpcr, %0"::"r"(saved_));
#endif
 }
 ScopedRealtimeFloatingPoint(const ScopedRealtimeFloatingPoint&)=delete;
 ScopedRealtimeFloatingPoint&operator=(const ScopedRealtimeFloatingPoint&)=delete;
};
}



// ---- macro_source_block.h ----




namespace spirebridge {
// One provider for the global macro curves. The owner controls when a lane
// can see the provider and when matrix outputs are refreshed.
class MacroSourceBlock {
public:
 void reset() {
  baseFrames_=0;
  for(auto& smoother : smoothers_) smoother.reset(0, 44100, 24);
  for(auto& output : published_) output = nullptr;
 }

 void setTarget(int index, float value) { smoothers_[index].setTarget(value); }

 void bind(MatrixSources& sources) const {
  for(int index = 0; index < 4; ++index) sources.channel[25 + index] = published_[index];
 }

 bool advance(int frames,float rate) {
  if(frames<1||frames>capacity)return false;
  baseFrames_=frames;
  for(int index=0;index<4;++index)base_[index]=smoothers_[index].process(frames,rate);
  return true;
 }

 bool process(const PreparedMatrix& matrix, MatrixSources sources, float rate, bool refresh) {
  if(!advance(sources.frames,rate))return false;
  return !refresh||evaluate(matrix,sources);
 }

 bool evaluate(const PreparedMatrix& matrix, MatrixSources sources,bool localPublished=true) {
  if(sources.frames<1||sources.frames>capacity||sources.frames!=baseFrames_)return false;
  // Native vector evaluation includes the complete last SIMD lane.
  sources.frames=(sources.frames+3)&~3;
  bind(sources);
  if(!localPublished)for(int i=25;i<29;i++)sources.channel[i]=nullptr;
  const float* next[4];
  for(int index = 0; index < 4; ++index) {
   const int target = 217 + index;
   const int count = matrix.count(target);
   const auto* routes = matrix.routes(target);
   bool missingProvider = false;
   for(int route = 0; route < count; ++route) {
    const int source = routes[route].source;
    if(source >= 25 && source <= 28 && unpublished(source)) missingProvider = true;
    if(!sources.channel[source]) continue;
    for(int depth = 0; depth < routes[route].depthCount; ++depth) {
     const auto& modifier = routes[route].depth[depth];
     if(unpublished(modifier.source1) || unpublished(modifier.source2)) missingProvider = true;
    }
   }
   next[index] = base_[index];
   if(!count || missingProvider) continue;
   if(!evaluateModulationVectorPrepared(base_[index], matrixOutput_[index], scratch_,
       capacity, matrix_curve_type[target], routes, count, sources, true)) return false;
   next[index] = matrixOutput_[index];
  }
  // Previous pointers may alias the buffers just updated above.
  for(int index = 0; index < 4; ++index) published_[index] = next[index];
#ifdef SPIREBRIDGE_MACRO_DIAGNOSTIC
  SPIREBRIDGE_MACRO_DIAGNOSTIC(published_, sources);
#endif
  return true;
 }

 MacroSourceBlock() { reset(); }
 MacroSourceBlock(const MacroSourceBlock&) = delete;
 MacroSourceBlock& operator=(const MacroSourceBlock&) = delete;

private:
 bool unpublished(int source) const {
  return source >= 25 && source <= 28 && !published_[source - 25];
 }

 static constexpr int capacity = 256;
 ParameterSmoother smoothers_[4];
 const float*base_[4]{};
 int baseFrames_=0;
 float matrixOutput_[4][capacity]{};
 float scratch_[capacity]{};
 const float* published_[4]{};
};
}



// ---- arp_step_scheduler.h ----

// ---- arp_step_pattern.h ----

#include <algorithm>
#include <cmath>

namespace spirebridge {
// Scheduler-to-router marker; the MIDI kernel receives a normal release.
inline constexpr int arpSilentStart = 113;
struct ArpStepPattern {
 int semitones = 0;
 int velocity = 0;
 float sourceLevel = 0;
 bool hold = false;

 bool decode(float pitchKnob, float velocityKnob) {
  if(!std::isfinite(pitchKnob)||!std::isfinite(velocityKnob)||
     pitchKnob<0||pitchKnob>1||velocityKnob<0||velocityKnob>1) return false;
  semitones = int(pitchKnob * 48.99f) - 24;
  sourceLevel=velocityKnob;
  velocity = int(velocityKnob * 127.99f);
  return true;
 }

 // Internal note numbers can be negative. The public MIDI input still
 // accepts only 0..127; the upper clamp is on the generated pitch.
 int noteFor(int root, int octave) const {
  return std::min(127, root + octave * 12 + semitones);
 }

 int velocityFor(int heldVelocity, int mode) const {
  if(mode==2) return velocity;
  if(mode==3) return velocity==0 ? 0 : std::min(127, heldVelocity+velocity);
  return heldVelocity;
 }
};
}



// ---- step_clock.h ----

#include <cmath>
#include <algorithm>
namespace spirebridge {
// Shared sample clock for sync steps. Float phase arithmetic is intentional:
// replacing it with a double clock changes Spire's event positions.
// MIDI ordering, note selection, transport sync/retrigger policies are external.
class StepClock {
 inline static constexpr float divisions[21]={3840,1920,960,480,240,180,160,120,90,80,60,45,40,30,22.5f,20,15,11.25f,10,7.5f,3.75f};
 float odd=0,even=0,phase_=0;int first=0,last=15,index_=0;bool active=false,pending=false,valid=false;
 float swing_=0,rate_=48000,bpm_=110;int division_=0;
 public:
 bool configure(float bpm,int division,float swing,int firstStep=0,int lastStep=15,float sampleRate=48000){valid=false;
  if(!std::isfinite(bpm)||!std::isfinite(swing)||!std::isfinite(sampleRate)||bpm<1||bpm>1000||division<0||division>20||swing<0||swing>1||firstStep<0||lastStep>15||firstStep>lastStep||sampleRate<44100||sampleRate>192000)return false;
  swing_=swing;rate_=sampleRate;division_=division;
  first=firstStep;last=lastStep;valid=true;return setTempo(bpm);
 }
 bool setTempo(float bpm){
  if(!valid||!std::isfinite(bpm)||bpm<1||bpm>1000)return false;
  bpm_=bpm;
  float base=bpm*(1.f/rate_);base/=divisions[division_];
  const float shaped=swing_*.6f;
  odd=base/(1.3f-shaped);even=base/(shaped+.7f);
  return true;
 }
 // Live division change: the running step countdown keeps its phase; the next steps use the new rate.
 bool setDivision(int division){if(!valid||division<0||division>20)return false;division_=division;return setTempo(bpm_);}
 bool setLastStep(int lastStep){if(!valid||lastStep<first||lastStep>15)return false;last=lastStep;return true;}
 bool setSwing(float swing){
  if(!valid||!std::isfinite(swing)||swing<0||swing>1)return false;
  if(swing==swing_)return true;
  swing_=swing;return setTempo(bpm_);
 }
 void trigger(){if(!valid)return;phase_=0;index_=first;active=true;pending=true;}
 void stop(){active=pending=false;}
 bool process(){if(!valid||!active)return false;bool changed=pending;pending=false;phase_+=index_&1?odd:even;if(phase_>=1){phase_+=-1.f;if(++index_>last)index_=first;changed=true;}return changed;}
 int index()const{return index_;}float phase()const{return phase_;}
 int holdSamples()const{return valid?int(1.f/(index_&1?odd:even))+5:0;}
 int gateSamples(float length,int minimum=1)const{if(!valid||!std::isfinite(length)||length<0||length>1)return 0;float n=(length*.99f)/(index_&1?odd:even);return std::max(minimum,int(n));}
};
}


#include <array>
#include <cstdint>

namespace spirebridge {
// Step mode for a supplied root and velocity. The caller owns held-key
// selection. Generated notes retain signed internal pitch.
class ArpStepScheduler {
 StepClock clock_;
 std::array<ArpStepPattern,16> pattern_{};
 float length_=0,sourceLevel_=0;
 int sourceRemaining_=0;
 int velocityMode_=0, remaining_=0, soundingNote_=0;
 int octave_=0,maxOctave_=0;
 bool started_=false, poly_=false;
 int overlapRemaining_=0, overlapNote_=0;
 bool sounding_=false, held_=false, unpublishedSilent_=false;
 std::array<int,152> chordTimers_{};
 int voiceMode_=0;
 int previousChordOffset_=0, previousStepNote_=0;bool previousChordHold_=false;
 struct Candidate {int note,velocity,order;};
 std::array<Candidate,1024> candidates_{};
 int candidateCount_=0, rank_=0, selector_=8, lastStep_=15;
 uint32_t rngA_=0x67452301u,rngB_=0xefcdab89u;

 Candidate select(){
  if(rank_>=candidateCount_||(lastStep_<15&&rank_>lastStep_))rank_=0;
  const int rank=rank_++;
  int index=rank;
  if(selector_==6){
   const int32_t value=static_cast<int32_t>(rngB_);
   rngA_^=rngB_;rngB_+=rngA_;
   const float unit=(float(value)*.5f)*(1.f/2147483648.f)+.5f;
   index=std::min(candidateCount_-1,int(unit*candidateCount_));
  }
  return {candidates_[index].note,candidates_[rank].velocity,0};
 }


 int startStep(const ArpStepPattern& step){
  sourceLevel_=step.sourceLevel;
  sourceRemaining_=step.hold?clock_.holdSamples():clock_.gateSamples(length_,0);
  return sourceRemaining_;
 }

 template<class Emit> void release(Emit& emit) {
  if(sounding_&&!unpublishedSilent_) emit(soundingNote_,0,112);
  sounding_=held_=unpublishedSilent_=false;
  remaining_=0;
 }

public:
 bool configure(float bpm,int division,float swing,float length,int lastStep,
                int velocityMode,const std::array<ArpStepPattern,16>& pattern,
                float sampleRate=48000,int maxOctave=0,bool poly=false,int selector=8) {
  if(sounding_||!std::isfinite(length)||length<0||length>1||
     velocityMode<0||velocityMode>3||maxOctave<0||maxOctave>3||selector<0||selector>9||
     !clock_.configure(bpm,division,swing,0,lastStep,sampleRate)) return false;
  clock_.stop();
  sourceRemaining_=0;
  length_=length;
  velocityMode_=velocityMode;
  pattern_=pattern;
  maxOctave_=maxOctave;
  poly_=poly;
  selector_=selector;lastStep_=lastStep;rank_=candidateCount_=0;
  rngA_=0x67452301u;rngB_=0xefcdab89u;
  chordTimers_.fill(0);previousStepNote_=0;previousChordHold_=false;
  return true;
 }

 void updateCandidates(const int* keys,int count,const std::array<int,128>& velocities){
  candidateCount_=0;
  if(selector_>=8)return;
  for(int i=0;i<count;i++)candidates_[i]={keys[i],velocities[keys[i]],i};
  candidateCount_=count;
  auto begin=candidates_.begin();
  if(selector_<6)std::sort(begin,begin+count,[](const Candidate&a,const Candidate&b){
   return a.note==b.note?a.order<b.order:a.note<b.note;
  });
  for(int octave=1;octave<=maxOctave_;octave++)for(int i=0;i<count;i++){
   auto candidate=candidates_[i];
   candidate.note+=12*octave;
   candidates_[candidateCount_++]=candidate;
  }
  if(selector_==1||(selector_>=4&&selector_<=5))std::reverse(begin,begin+candidateCount_);
  if(selector_>=2&&selector_<=5){
   const bool repeat=selector_==3||selector_==5;
   /* One held key over several octaves: Up/Down and Down/Up repeat the turning note at the top of the list (not at its
      start). Stage 8, clean-patch grid vs Native: 1 key x octave 1/2 gives 57 57 45 / 57 69 69 57 45 (2 keys: no repeat). */
   const bool single=!repeat&&count==1&&maxOctave_>0;
   const int last=candidateCount_-1,first=repeat?0:1;
   for(int i=last-(repeat||single?0:1);i>=first;i--)candidates_[candidateCount_++]=candidates_[i];
  }
 }

 bool setGateControls(float length,float swing){
  if(!std::isfinite(length)||length<0||length>1||!clock_.setSwing(swing))return false;
  length_=length;return true;
 }

 bool setTempo(float bpm){return clock_.setTempo(bpm);}
 void clearSource(){sourceRemaining_=0;sourceLevel_=0;}
 // Live pattern/switch edits; the candidate list keeps its order until the held keys change.
 void setStepHold(int step,bool hold){pattern_[step].hold=hold;}
 // Mono Chord velocity mode 2 whose first step is a rest (zero velocity): a leading silent timer before the first attack.
 void setVoiceMode(int mode){voiceMode_=mode;}
 bool leadingChordRest()const{return velocityMode_==2&&!pattern_[0].velocity;}
 bool setLastStep(int lastStep){if(!clock_.setLastStep(lastStep))return false;lastStep_=lastStep;return true;}
 bool setVelocityMode(int mode){if(mode<0||mode>3)return false;velocityMode_=mode;return true;}
 bool setMaxOctave(int octave){if(octave<0||octave>3)return false;maxOctave_=octave;return true;}
 bool setSelector(int selector){if(selector<0||selector>9)return false;selector_=selector;return true;}
 bool setDivision(int division){return clock_.setDivision(division);}

 void trigger() { octave_=0;previousChordOffset_=0;previousChordHold_=false;rank_=0;started_=false;clock_.trigger(); }

 template<class Emit> void stop(Emit&& emit) {
  clock_.stop();
  if(overlapRemaining_)emit(overlapNote_,0,112);
  overlapRemaining_=0;
  for(int i=0;i<int(chordTimers_.size());i++)if(chordTimers_[i]){emit(i-24,0,112);chordTimers_[i]=0;}
  release(emit);
 }

 float nextSourceSample(){
  if(!sourceRemaining_)return 0;
  --sourceRemaining_;return sourceLevel_;
 }

 template<class Emit> void processChord(const std::array<int,128>& velocities,Emit&& emit) {
  // Notes started in Step mode before a live Mode switch keep their own countdowns (idle otherwise).
  if(overlapRemaining_>0&&--overlapRemaining_==0)emit(overlapNote_,0,112);
  if(remaining_>0&&--remaining_==0) release(emit);
  const bool stepChanged=clock_.process();
  if(stepChanged){
   const int index=clock_.index();
   if(started_&&index==0)octave_=(octave_+1)%(maxOctave_+1);
   started_=true;
   const auto& step=pattern_[index];
   const int duration=startStep(step);
   /* Poly Chord too: a velocity-mode rest right after a Hold step keeps the held step's offset, so the held chord notes
      extend instead of silent restarts on the new offset (stage 8: UPLIFT 1/2/3, SEQ Workout, Arp - Flow, SQ Hands Up,
      TEMPLE OF RA exact; drift draws checked against Native voice pitch). */
   const bool restAfterHold=poly_&&previousChordHold_;previousChordHold_=step.hold;
   bool wasSounding=false;
   if(!poly_)for(int timer:chordTimers_)wasSounding=wasSounding||timer>0;
   int offset=step.semitones+12*octave_;
   if((!poly_||restAfterHold)&&velocityMode_>=2&&!step.velocity)offset=previousChordOffset_;
   previousChordOffset_=offset;
   for(int key=0;key<128;key++)if(velocities[key]){
    const int note=std::min(127,key+offset);
    const int velocity=step.velocityFor(velocities[key],velocityMode_);
    auto& timer=chordTimers_[note+24];
    if(timer)timer+=duration;
    else if(velocity||velocityMode_==2){ /* Poly too (stage 8): silent chord starts consume drift */
     timer=std::max(1,duration)+1;
     // A zero-velocity chord entry silences the envelope but remains timed.
     emit(note,velocity,velocity?(wasSounding?6:7):arpSilentStart);
    }
   }
  }
  for(int i=0;i<int(chordTimers_.size());i++)
   if(chordTimers_[i]>0&&--chordTimers_[i]==0)emit(i-24,0,112);
 }

 template<class Emit> void process(int root,int heldVelocity,Emit&& emit) {
  if(overlapRemaining_>0&&--overlapRemaining_==0)emit(overlapNote_,0,112);
  if(remaining_>0&&--remaining_==0) release(emit);
  // Chord notes started before a live Mode switch keep counting down (idle otherwise).
  for(int i=0;i<int(chordTimers_.size());i++)
   if(chordTimers_[i]>0&&--chordTimers_[i]==0)emit(i-24,0,112);
  if(!clock_.process()) return;
  const int index=clock_.index();
  if(started_&&index==0)octave_=(octave_+1)%(maxOctave_+1);
  started_=true;
  const auto& step=pattern_[index];
  int note=step.noteFor(root,octave_);
  if(selector_<8&&candidateCount_){
   const auto key=select();
   note=std::min(127,key.note);heldVelocity=key.velocity;
  }
  const int velocity=step.velocityFor(heldVelocity,velocityMode_);
  // Native 0x32dd2c / 0x32e29d: a pattern-velocity rest retains the
  // previously selected pitch, including across a stopped/restarted phrase.
  if(selector_<=8&&velocityMode_==2&&!step.velocity)note=previousStepNote_;
  previousStepNote_=note;
  const int duration=startStep(step);
  const bool tied=sounding_&&held_;
  if(tied&&(!velocity||note==soundingNote_||(!duration&&velocityMode_==0))){
   remaining_+=duration;
   held_=step.hold;
   return;
  }
  if(!tied) release(emit);
  // Selectors retain both gated and held silent notes, with a silent start and timed release.
  // Step8 keeps the silent timer too, but suppresses its initial MIDI event/source wake.
  if(!velocity){if(selector_<=8&&velocityMode_==2){soundingNote_=note;sounding_=true;held_=step.hold;remaining_=std::max(1,duration);unpublishedSilent_=selector_==8;if(selector_<8)emit(note,0,arpSilentStart);}return;}
  if(tied&&poly_){
   overlapRemaining_=remaining_;
   overlapNote_=soundingNote_;
  }
  /* Mode 8 in voice mode 1: a tied (Hold) successor retriggers as legato but keeps the sounding pitch; the new step's
     offset is not applied (stage 8, ARP - No Going Back: user MIDI transcription of Native OSC2, step5 +2 not heard). */
  if(tied&&selector_==8&&voiceMode_==1&&!unpublishedSilent_&&!duration)note=soundingNote_; /* zero-length step only; a silent held rest takes the new pitch */
  const bool legato=tied&&!unpublishedSilent_;
  unpublishedSilent_=false;
  soundingNote_=note;
  sounding_=true;
  held_=step.hold;
  remaining_=std::max(1,duration);
  emit(soundingNote_,velocity,legato&&!poly_?6:7);
 }
};
}



// ---- stepper_clock.h ----

#include <array>
#include <cmath>

namespace spirebridge {
// Stepper publishes the current position before advancing the float clock.
struct StepperPosition {int index; float phase;};

class StepperClock {
 inline static constexpr std::array<float,21> divisions{3840,1920,960,480,240,180,160,120,90,80,60,45,40,30,22.5f,20,15,11.25f,10,7.5f,3.75f};
 float phase_=0;
 int index_=0;
 bool active_=false;
public:
 static float increment(int mode,float rate,int division,float bpm,float sampleRate) {
  constexpr std::array<float,12> rates{0,.06f,.17f,.33f,.83f,1.25f,2,2.9f,5,10,30,100};
  if(!std::isfinite(sampleRate)||sampleRate<=0)return 0;
  const float reciprocal=1.f/sampleRate;
  if(mode!=0){
   if(division<0||division>=int(divisions.size())||!std::isfinite(bpm)||bpm<=0)return 0;
   return (bpm*reciprocal)/divisions[division];
  }
  if(!std::isfinite(rate)||rate<0||rate>1)return 0;
  const float position=rate*11.f;
  const int i=int(position),next=i<11?i+1:0;
  return (rates[i]+(rates[next]-rates[i])*(position-i))*reciprocal;
 }

 void align(float ppq,int frame,float bpm,float sampleRate,int division,int first,int last) {
  const int position=int(ppq*512.f+3.06f);
  const float rounded=float(position>>1)*(1.f/256.f);
  const float offset=(float(frame)*(1.f/15.f)*bpm)*(1.f/sampleRate);
  const float quantized=std::trunc((rounded+offset)*100.f)*.01f;
  const float steps=quantized/(divisions[division]*(1.f/60.f));
  const int whole=int(steps),length=last-first+1;
  index_=first+((whole%length)+length)%length;
  phase_=steps-std::trunc(steps);
  if(phase_<0)phase_+=1;
  phase_/=1.f+(index_&1?-.15f:.15f);
  active_=true;
 }

 // oddStep>=0: odd steps advance by oddStep (Arp swing shared by a Stepper on the Arp division, see VoiceEngine::renderSteppers).
 StepperPosition process(float step,int first,int last,bool loop,bool trigger,bool retrigger,float oddStep=-1.f) {
  if(trigger){
   active_=true;
   // Native: a retrigger starts at step 0; Start only applies when the loop wraps (measured start4/stop11, 2026-11-15).
   if(retrigger){index_=loop?0:first;phase_=0;}
  }
  const StepperPosition current{index_,phase_};
  if(active_){
   phase_+=(oddStep>=0.f&&(index_&1))?oddStep:step;
   if(phase_>=1.f){
    phase_-=1.f;
    if(++index_>last){
     if(loop||!retrigger)index_=first;
     else {index_=last;phase_=current.phase;active_=false;}
    }
   }
  }
  return current;
 }
};
}



// ---- stepper_curve.h ----

#include <algorithm>
#include <array>
#include <cmath>

namespace spirebridge {
// Build the step's 64-sample curve off the audio thread. Both interior
// Bézier control points share the same (x,y).
class StepperCurve {
 std::array<float,64> values_{};
 // Host alignment can publish a phase above one before the first tick.
 // Native reads the following Bézier x positions in that case.
 std::array<float,12> alignmentTail_{};
 bool discrete_=false;
public:
 bool prepare(float start,float end,float x,float y,int repeats,bool hold) {
  for(float value:{start,end,x,y})
   if(!std::isfinite(value)||value<0||value>1)return false;
  if(repeats<1||repeats>4)return false;
  std::array<float,64> raw{};
  alignmentTail_.fill(0);
  if(hold){
   const float boundary=std::clamp(x,.01f,.95f)*64.f;
   for(int i=0;i<64;i++)raw[i]=i<boundary?start:end;
  }else{
   // Keep the rounded 40th point before the exact endpoint at index 41.
   std::array<float,42> xs{},ys{};
   xs.back()=1;ys.front()=start;ys.back()=end;
   // The original advances four independent float positions by .1.
   // A single i*.025 changes rounding in both coordinates.
   std::array<float,4> positions{.025f,.05f,.075f,.1f};
   for(int i=1;i<=40;i++){
    float& position=positions[(i-1)%4];
    const float t=position,u=1.f-t,t3=t*t*t;
    position+=.1f;
    xs[i]=(3.f*t*u)*x+t3;
    ys[i]=(start*(u*u)+y*(3.f*t))*u+end*t3;
   }
   std::copy_n(xs.begin(),alignmentTail_.size(),alignmentTail_.begin());
   int segment=0;
   for(int i=0;i<64;i++){
    const float target=float(i)*(1.f/63.f);
    while(segment<40&&target>xs[segment+1])++segment;
    const float width=xs[segment+1]-xs[segment];
    raw[i]=width>0?ys[segment]+(ys[segment+1]-ys[segment])*(target-xs[segment])/width:ys[segment];
   }
  }
  int source=0;
  for(float& value:values_){
   value=raw[source];
   source+=repeats;
   if(source>=63){value=raw.back();source=0;}
  }
  values_.back()=raw.back();
  discrete_=hold||start==end;
  return true;
 }

 float sample(float phase)const {
  const float position=std::clamp(phase*63.f,0.f,75.f);
  const int index=int(position);
  const float base=index<64?values_[index]:alignmentTail_[index-64];
  if(discrete_)return base;
  return base+(values_[(index+1)%64]-base)*(position-index);
 }
};
}




// ---- shared_post_chain.h ----

// ---- shaper.h ----

// ---- shaper_filter.h ----

// ---- shaper_filter_controls.h ----

namespace spirebridge {
inline const auto shaperFilterFrequency=makeCurve<121>([](double u,double x){
 int i=int(u*120+.5);
 if(i==120)return 0.;
 if(i==119)return .738;
 double hz=std::exp2((i+(i>1?1:0))/12.);
 double w=.00077737*hz; return std::round(1e6*w*(1-w*w*(.04345+.0041*w*w)))/1e6;
});
}


#include <cmath>
#include <algorithm>
namespace spirebridge {
// Pre/post Shaper SVF primitive only. Saturation, HQ oversampling and wet mix external.
class ShaperFilter {
 struct State {float low=0,band=0,high=0,notch=0;} state[2];
 float f=0,damping=1.2;int mode_=0;bool valid=false;
 float channel(float x,State&s){float sum=0;for(int step=0;step<2;step++){s.notch=x-s.band*damping;s.low=f*s.band+s.low;s.high=s.notch-s.low;s.band=f*s.high+s.band;float v=(mode_==0?s.low:(mode_==1?s.band:s.high))*.5f;sum=step==0?v:v+sum;}return sum;}
 public:
 bool configure(float cutoff,int mode,float dampingValue,float sampleRate=48000){valid=false;if(!std::isfinite(cutoff)||!std::isfinite(dampingValue)||!std::isfinite(sampleRate)||cutoff<0||cutoff>1||mode<0||mode>2||(dampingValue!=1.2f&&dampingValue!=2.f)||sampleRate<44100||sampleRate>192000)return false;float p=cutoff*119;int i=int(p);f=shaperFilterFrequency[i]+(shaperFilterFrequency[i+1]-shaperFilterFrequency[i])*(p-i);if(sampleRate!=44100)f*=44100.f/sampleRate;damping=dampingValue;mode_=mode;valid=true;return true;}
 void reset(){state[0]=State{};state[1]=State{};}
 void process(float&l,float&r){if(!valid){l=r=0;return;}l=channel(l,state[0]);r=channel(r,state[1]);}
};
}




// ---- shaper_quantizer.h ----

#include <algorithm>
#include <cmath>
#include <cstdint>
namespace spirebridge {
// Native post-Shaper 0x2ea430. Stateful sample hold and asymmetric integer quantization.
// Inputs are normalized controls, not bit counts/Hz. State survives block boundaries.
class ShaperQuantizer {
 int counter_=0;float heldL_=0,heldR_=0,sr_=48000;int oversample_=1;
 static float curve(const float*t,float v){float u=std::clamp(v,0.f,1.f)*31.f;int i=int(u);if(i>30)i=30;float f=u-i;return t[i]+(t[i+1]-t[i])*f;}
 static int nativeTruncate(float x){if(!std::isfinite(x)||x>=2147483648.f||x< -2147483648.f)return INT32_MIN;return int(x);}
 static float quantize(float x,float q){float v=q+q;v=v*x;v=v+.5f;int i=nativeTruncate(v); // defined arithmetic shift for negative values
  int half=i>=0?i/2:-int((-(int64_t)i+1)/2);return float(half)/q;}
 void tick(float&l,float&r,float q,int interval){++counter_;if(counter_>=interval){heldL_=quantize(l,q);heldR_=quantize(r,q);counter_=0;}l=heldL_;r=heldR_;}
 public:
 bool configure(float sr=48000,int oversample=1){if(!std::isfinite(sr)||sr<32000||sr>192000||(oversample!=1&&oversample!=8))return false;sr_=sr;oversample_=oversample;return true;}
 void reset(){counter_=0;heldL_=heldR_=0;}
 bool restoreState(int counter,float left=0,float right=0){if(counter<0||counter>1000000||!std::isfinite(left)||!std::isfinite(right))return false;counter_=counter;heldL_=left;heldR_=right;return true;}
 void process(float*l,float*r,const float*bits,const float*rate,int frames){if(!l||!r||!bits||!rate||frames<=0)return;
  float scale=float(oversample_)*220.f;scale=scale*(44100.f/sr_);
  for(int n=0;n<frames;n++){float q=curve(shaperBitCurve,bits[n]);float interval=curve(shaperRateCurve,rate[n]);interval=interval*scale;interval=interval+1.f;
   tick(l[n],r[n],q,int(interval));}
 }
 int counter()const{return counter_;}
 // Controls are zero-order-held for each base-rate frame during HQ x8 processing.
 void processHeld(float*l,float*r,const float*bits,const float*rate,int frames,int copies){if(!l||!r||!bits||!rate||frames<=0||(copies!=1&&copies!=8))return;
  float scale=float(oversample_)*220.f;scale=scale*(44100.f/sr_);for(int i=0;i<frames;i++){float q=curve(shaperBitCurve,bits[i]),interval=curve(shaperRateCurve,rate[i]);interval=interval*scale;interval=interval+1.f;for(int j=0;j<copies;j++){int k=i*copies+j;tick(l[k],r[k],q,int(interval));}}}
 void process(float*l,float*r,float bits,float rate,int frames){if(!l||!r||frames<=0)return;float q=curve(shaperBitCurve,bits);float scale=float(oversample_)*220.f;scale=scale*(44100.f/sr_);float interval=curve(shaperRateCurve,rate);interval=interval*scale;interval=interval+1.f;for(int i=0;i<frames;i++)tick(l[i],r[i],q,int(interval));}
};
}


#include <cmath>

// ---- native_reciprocal.h ----

#include <array>
#include <cstdint>
#include <cstring>
#if defined(__SSE__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 1)
#include <xmmintrin.h>
#endif
namespace spirebridge {
namespace detail {
// Mathematical midpoint/quantization recipe for the measured Intel RCP seed.
// No audio data or binary-derived coefficient dump. Input domain: [1,2].
inline constexpr auto reciprocalSeeds=[](){std::array<uint16_t,2048> values{};for(unsigned i=0;i<values.size();i++){unsigned denominator=4097+2*i;values[i]=uint16_t((33554432+denominator/2)/denominator);}return values;}();
}
inline float portableReciprocalOneToTwo(float x){
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
 if(!(x>=1.f&&x<=2.f))return 1.f/x;
 uint32_t bits;std::memcpy(&bits,&x,sizeof(bits));
 float estimate=float(detail::reciprocalSeeds[(bits&0x7fffffu)>>12])*0x1p-13f;
 if(x==2.f)estimate*=.5f;
 float product=x*estimate,error=1.f-product,correction=error*estimate;
 return estimate+correction;
}
// Same RCP + one non-fused Newton step as native mode6. Caller supplies [1,2].
inline float reciprocalOneToTwo(float x){
#if (defined(__SSE__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 1)) && !defined(SPIREBRIDGE_PORTABLE_RECIPROCAL)
 __m128 r=_mm_rcp_ss(_mm_set_ss(x));return _mm_cvtss_f32(_mm_add_ss(r,_mm_mul_ss(_mm_sub_ss(_mm_set_ss(1.f),_mm_mul_ss(_mm_set_ss(x),r)),r)));
#else
 return portableReciprocalOneToTwo(x);
#endif
}
}


namespace spirebridge {
// Shaper FX, non-HQ path of slot 8 (0x2e3960 -> 0x2e4055 -> 0x2e5062 -> mode table 0x2e70f4 -> core 0x2e7620).
// f = HP_lowcut(LP_hicut(x)); rest = x - f; y = p2/(1+d) * T(u), u = (p1*D(d)+p3)*f + 0.5 clamped (flag 0) or wrapped (flag 1);
// L = y + (1+2D)*rest; out = wet*L + (1-wet)*x.
// HQ (shp_hq, 0x2e3b99/0x2e4beb/0x2e55bf): v = RBJ lowpass(zero-order hold x8 of f) with f0 1378.125, Q 1.0259684 evaluated at the base rate
// (0x2df530 type 0, so the corner sits at 8*1378.125 Hz of the x8 stream); y = mean of 8 core(v); rest = x - mean of 8 v.
// Mode 6 (0x2e8bd0) uses asymmetric two-table distortion. Band omits the residual and adds the corrective HQ peak; bit/SR quantization follows distortion and the residual mix.
// Silence rule (0x2e7796/0x2e8b6f): per channel and per FX call block, if sum|f| <= 0.01 the shaped part y is zeroed (rest is still added),
// so processBlock() must be fed the same block partition as the reference (slot 8 call size). Mode 6 has no silence gate. Constant bit/SR controls are accepted; initial hold state and smoothing transients are a separate lifecycle concern.
class Shaper {
 struct Mode {const float*table;int size;int flag;float p1,p2,p3;};
 inline static const Mode modes[11]={{shaperTable0,1024,0,60.f,.4f,1.f},{shaperTable1,1024,0,150.f,.4f,1.f},{shaperTable2,1024,0,150.f,.4f,1.f},{shaperTable3,1024,0,500.f,.42f,1.f},{shaperTable4,1024,0,200.f,.4f,1.f},{shaperTable5,32,0,60.f,.4f,1.f},{nullptr,0,0,0,0,0},{shaperTable7,5,1,62.38f,.4f,.74f},{shaperTable8,1024,1,79.6178f,.4f,.1592f},{nullptr,0,0,0,0,0},{nullptr,0,0,0,0,0}};
 ShaperFilter hicut,lowcut;ShaperQuantizer quantizer_;const Mode*m=nullptr;int mode_=0;float sampleRate_=48000;
 // Native HQ reducer sums SIMD lanes before the horizontal reduction.
 static float sumEight(const float*x){float a=x[0]+x[4],b=x[1]+x[5],c=x[2]+x[6],d=x[3]+x[7];return (d+b)+(c+a);}
 static float curve(float d){float u=std::fmin(std::fmax(d,0.f),1.f)*31.f;int i=int(u);if(i>30)i=30;float f=u-float(i);return shaperDriveCurve[i]+(shaperDriveCurve[i+1]-shaperDriveCurve[i])*f;}
 static float tableRead(const float*table,float v){v=std::fmin(std::fmax(v,0.f),1.f)*1023.f;int i=int(v);if(i>1022)i=1022;float f=v-float(i);return table[i]+(table[i+1]-table[i])*f;}
 float core(float x,float d,float D)const{if(mode_==6){float g=D*180.f;g=g+1.f;float p=std::fmin(std::fmax(x,0.f),10.f)*g;p=p+.5f;float n=std::fmin(std::fmax(x,-10.f),0.f)*g;n=n*.25f;n=n+1.f;float y=tableRead(shaperNegativeTable6,n)+tableRead(shaperTable3,p);return (y*.42f)*reciprocalOneToTwo(1.f+d);}float v=x*(D*m->p1+m->p3)+.5f;if(m->flag)v-=std::floor(v);else v=std::fmin(std::fmax(v,0.f),1.f);v*=float(m->size-1);int i=int(v);if(i>m->size-2)i=m->size-2;float f=v-float(i);float t=m->table[i]+(m->table[i+1]-m->table[i])*f;return (t*m->p2)*reciprocalOneToTwo(1.f+d);}
 static constexpr int maxBlock=1024,os=8;float fl_[maxBlock],fr_[maxBlock],vl_[maxBlock*os],vr_[maxBlock*os];bool hq_=false,band_=false;
 // 0x2df530 processing loop: Direct Form I in float with float coefficients, y = ((b0*x + b1*x1) + b2*x2) - (a1*y1 + a2*y2).
 struct Lp{float b0=0,b1=0,b2=0,a1=0,a2=0;float x1[2]{},x2[2]{},y1[2]{},y2[2]{};void set(double sr){const double w=2*3.14159265358979323846*1378.125/sr,al=std::sin(w)/(2*1.0259684),c=std::cos(w),a0=1+al;b0=float((1-c)/2/a0);b1=float((1-c)/a0);b2=b0;a1=float(-2*c/a0);a2=float((1-al)/a0);}
  void setPeak(double sr){double w=2*3.14159265358979323846*20200./sr,A=std::exp2(5.769051551818848*.08304820237218406),alpha=std::sin(w)/(2*.26072958111763),c=std::cos(w);float den=float(1+alpha/A);double inv=1./double(den);b0=float(double(float(1+alpha*A))*inv);b1=float(double(float(-2*c))*inv);b2=float(double(float(1-alpha*A))*inv);a1=b1;a2=float(double(float(1-alpha/A))*inv);}
  float run(float x,int ch){float y=(b0*x+b1*x1[ch]+b2*x2[ch])-(a1*y1[ch]+a2*y2[ch]);x2[ch]=x1[ch];x1[ch]=x;y2[ch]=y1[ch];y1[ch]=y;return y;}void reset(){for(int c=0;c<2;c++)x1[c]=x2[c]=y1[c]=y2[c]=0;}} lp_,postEq_;
 public:
 bool configure(int mode,float hicutValue,float lowcutValue,float sampleRate=48000,bool hq=false,bool band=false){m=nullptr;sampleRate_=sampleRate;mode_=mode;hq_=hq;band_=band;lp_.set(sampleRate);postEq_.setPeak(sampleRate);if(mode<0||mode>10)return false;if(!hicut.configure(hicutValue,0,1.2f,sampleRate)||!lowcut.configure(lowcutValue,2,2.f,sampleRate))return false;quantizer_.configure(sampleRate,hq?8:1);m=&modes[mode];return true;}
 void reset(){hicut.reset();lowcut.reset();lp_.reset();postEq_.reset();quantizer_.reset();}
 // Live shaper choice (Native: stateless switch, filter/quantizer states continue). No allocation.
 bool setMode(int mode){if(!m||mode<0||mode>10)return false;mode_=mode;m=&modes[mode];return true;}
 bool setBand(bool band){if(!m)return false;band_=band;return true;}
 bool setHq(bool hq){if(!m||!quantizer_.configure(sampleRate_,hq?8:1))return false;hq_=hq;return true;}
 bool restoreQuantizerState(int counter,float left=0,float right=0){return quantizer_.restoreState(counter,left,right);}
 void process(float&l,float&r,float drive,float wet){processBlock(&l,&r,1,drive,wet);}

  // Block form with the native silence rule; n <= maxBlock. Allocation-free.
 void processBlock(float*l,float*r,int n,float drive,float wet,float bits=1.f,float rate=1.f){if(!m||n<0||n>maxBlock){for(int i=0;i<n&&i<maxBlock;i++)l[i]=r[i]=0;return;}if(mode_>=9){
   for(int i=0;i<n;i++){fl_[i]=l[i];fr_[i]=r[i];if(mode_==9&&band_){hicut.process(fl_[i],fr_[i]);lowcut.process(fl_[i],fr_[i]);}}
   if(hq_){for(int i=0;i<n;i++)for(int j=0;j<os;j++){vl_[os*i+j]=lp_.run(fl_[i],0);vr_[os*i+j]=lp_.run(fr_[i],1);}quantizer_.process(vl_,vr_,bits,rate,n*os);
    for(int i=0;i<n;i++){float a=sumEight(vl_+os*i),b=sumEight(vr_+os*i);fl_[i]=postEq_.run(a*.125f,0);fr_[i]=postEq_.run(b*.125f,1);}
   }else quantizer_.process(fl_,fr_,bits,rate,n);
   for(int i=0;i<n;i++){if(mode_==9&&!band_){hicut.process(fl_[i],fr_[i]);lowcut.process(fl_[i],fr_[i]);}float xl=l[i],xr=r[i];l[i]=wet*fl_[i]+(1.f-wet)*xl;r[i]=wet*fr_[i]+(1.f-wet)*xr;}return;}
  float sl=0,sr=0;for(int i=0;i<n;i++){fl_[i]=l[i];fr_[i]=r[i];hicut.process(fl_[i],fr_[i]);lowcut.process(fl_[i],fr_[i]);sl+=std::fabs(fl_[i]);sr+=std::fabs(fr_[i]);}
  float D=curve(drive),g=1.f+2.f*D;
  if(hq_){sl=sr=0;for(int i=0;i<n;i++)for(int j=0;j<os;j++){float a=lp_.run(fl_[i],0),b=lp_.run(fr_[i],1);vl_[os*i+j]=a;vr_[os*i+j]=b;sl+=std::fabs(a);sr+=std::fabs(b);}
   bool onL=mode_==6||sl>.01f,onR=mode_==6||sr>.01f;
   for(int i=0;i<n;i++)for(int j=0;j<os;j++){int k=os*i+j;float a=vl_[k],b=vr_[k];vl_[k]=(onL?core(a,drive,D):0.f)+(band_?0.f:g*(l[i]-a));vr_[k]=(onR?core(b,drive,D):0.f)+(band_?0.f:g*(r[i]-b));}
   quantizer_.process(vl_,vr_,bits,rate,n*os);
   for(int i=0;i<n;i++){float yl=sumEight(vl_+os*i),yr=sumEight(vr_+os*i);float xl=l[i],xr=r[i];float ol=yl*.125f,orr=yr*.125f;if(band_){ol=postEq_.run(ol,0);orr=postEq_.run(orr,1);}l[i]=wet*ol+(1.f-wet)*xl;r[i]=wet*orr+(1.f-wet)*xr;}return;}
  bool onL=mode_==6||sl>.01f,onR=mode_==6||sr>.01f;
  for(int i=0;i<n;i++){fl_[i]=(onL?core(fl_[i],drive,D):0.f)+(band_?0.f:g*(l[i]-fl_[i]));fr_[i]=(onR?core(fr_[i],drive,D):0.f)+(band_?0.f:g*(r[i]-fr_[i]));}
  quantizer_.process(fl_,fr_,bits,rate,n);
  for(int i=0;i<n;i++){float xl=l[i],xr=r[i];l[i]=wet*fl_[i]+(1.f-wet)*xl;r[i]=wet*fr_[i]+(1.f-wet)*xr;}}

 // Stateless transfer probe, excluding filters/oversampling/mix.
 float transfer(float x,float drive)const{return core(x,drive,curve(drive));}
 int quantizerCounter()const{return quantizer_.counter();}
 // Vector controls: drive,bit,SR,hicut,lowcut,wet. Keep full-block silence gating;
 // rendering single samples would change the nonlinear algorithm's threshold.
 bool processBlockControlled(float*l,float*r,int n,const float*const*control){if(!m||!l||!r||!control||n<1||n>maxBlock)return false;for(int k=0;k<6;k++){if(!control[k])return false;for(int i=0;i<n;i++)if(!std::isfinite(control[k][i])||control[k][i]<0||control[k][i]>1)return false;}
  auto filter=[&](int i,float&a,float&b){if(!hicut.configure(control[3][i],0,1.2f,sampleRate_)||!lowcut.configure(control[4][i],2,2.f,sampleRate_))return false;hicut.process(a,b);lowcut.process(a,b);return true;};
  if(mode_>=9){for(int i=0;i<n;i++){fl_[i]=l[i];fr_[i]=r[i];if(mode_==9&&band_&&!filter(i,fl_[i],fr_[i]))return false;}
   if(hq_){for(int i=0;i<n;i++)for(int j=0;j<os;j++){vl_[os*i+j]=lp_.run(fl_[i],0);vr_[os*i+j]=lp_.run(fr_[i],1);}quantizer_.processHeld(vl_,vr_,control[1],control[2],n,os);for(int i=0;i<n;i++){float a=sumEight(vl_+os*i),b=sumEight(vr_+os*i);fl_[i]=postEq_.run(a*.125f,0);fr_[i]=postEq_.run(b*.125f,1);}}
   else quantizer_.processHeld(fl_,fr_,control[1],control[2],n,1);
   for(int i=0;i<n;i++){if(mode_==9&&!band_&&!filter(i,fl_[i],fr_[i]))return false;float wet=control[5][i],a=l[i],b=r[i];l[i]=wet*fl_[i]+(1.f-wet)*a;r[i]=wet*fr_[i]+(1.f-wet)*b;}return true;}
  float sl=0,sr=0;for(int i=0;i<n;i++){fl_[i]=l[i];fr_[i]=r[i];if(!filter(i,fl_[i],fr_[i]))return false;sl+=std::fabs(fl_[i]);sr+=std::fabs(fr_[i]);}
  if(hq_){sl=sr=0;for(int i=0;i<n;i++)for(int j=0;j<os;j++){float a=lp_.run(fl_[i],0),b=lp_.run(fr_[i],1);vl_[os*i+j]=a;vr_[os*i+j]=b;sl+=std::fabs(a);sr+=std::fabs(b);}bool onL=mode_==6||sl>.01f,onR=mode_==6||sr>.01f;
   for(int i=0;i<n;i++){float drive=control[0][i],D=curve(drive),g=1.f+2.f*D;for(int j=0;j<os;j++){int k=os*i+j;float a=vl_[k],b=vr_[k];vl_[k]=(onL?core(a,drive,D):0.f)+(band_?0.f:g*(l[i]-a));vr_[k]=(onR?core(b,drive,D):0.f)+(band_?0.f:g*(r[i]-b));}}
   quantizer_.processHeld(vl_,vr_,control[1],control[2],n,os);for(int i=0;i<n;i++){float a=sumEight(vl_+os*i),b=sumEight(vr_+os*i);float wet=control[5][i],xl=l[i],xr=r[i];a*=.125f;b*=.125f;if(band_){a=postEq_.run(a,0);b=postEq_.run(b,1);}l[i]=wet*a+(1.f-wet)*xl;r[i]=wet*b+(1.f-wet)*xr;}return true;}
  bool onL=mode_==6||sl>.01f,onR=mode_==6||sr>.01f;for(int i=0;i<n;i++){float drive=control[0][i],D=curve(drive),g=1.f+2.f*D;fl_[i]=(onL?core(fl_[i],drive,D):0.f)+(band_?0.f:g*(l[i]-fl_[i]));fr_[i]=(onR?core(fr_[i],drive,D):0.f)+(band_?0.f:g*(r[i]-fr_[i]));}
  quantizer_.processHeld(fl_,fr_,control[1],control[2],n,1);for(int i=0;i<n;i++){float wet=control[5][i],a=l[i],b=r[i];l[i]=wet*fl_[i]+(1.f-wet)*a;r[i]=wet*fr_[i]+(1.f-wet)*b;}return true;
 }

};
}



// ---- phaser.h ----

#include <cmath>
#include <algorithm>
namespace spirebridge {
// Phaser FX node17, slot8 0x2fb8f0: allpass modes0..5 and four parallel
// formant branches in modes6..8. Controls arrive already smoothed; initialization
// and phs_pre routing are owned by the surrounding shared FX chain.
class Phaser {
 float shapeTable[256]{},freqTable[120]{};float phase_=0,feedback_[2]{},state_[2][12]{};float formantState_[2][4][2]{},formantFeedback_[2][4]{};int mode_=-1,stages_=0;float sr_=48000,inverseRate_=1.f/48000;
 static float rateHz(float r){static constexpr float R[12]={0,.06f,.17f,.33f,.83f,1.25f,2,2.9f,5,10,30,100};float x=std::clamp(r,0.f,1.f)*11;int i=std::min(10,int(x));return R[i]+(R[i+1]-R[i])*(x-float(i));}
 float shape(float p)const{if(p>1)p-=1;float x=p*255;int i=int(x);float delta=(shapeTable[i==255?0:i+1]-shapeTable[i])*(x-float(i));float tri=p>.5f?2-2*p:2*p;return ((shapeTable[i]-tri)+delta)*.6f+tri;}
 float cutoff(float p)const{float x=std::clamp(p,0.f,1.f)*119;int i=std::min(118,int(x));return (freqTable[i]+(freqTable[i+1]-freqTable[i])*(x-float(i)))*inverseRate_;}
 void formant(float&l,float&r,float freq,float fb,float spread,float depth,float wet){
  static constexpr float hz[4][5]={{805,660,305,480,325},{1140,1670,2300,890,600},{2900,2660,3000,2400,2400},{3900,3600,3650,3300,3400}};
  float morph=(1.f-freq)*shape(phase_);morph=morph*depth;morph=morph+freq;
  float pos=std::clamp(morph,0.f,1.f)*4.f;int index=std::min(3,int(pos));float fraction=pos-float(index);
  float input[2]={l,r},sum[2]{},feedback=fb*-.090000004f;feedback=feedback+-.9f;
  for(int b=0;b<4;b++){
   float f=(hz[b][index+1]-hz[b][index])*fraction;f=f+hz[b][index];
   if(mode_==6){f=f*1.2f;f=f+-100.f;}else{f=f*1.5f;if(mode_==8)f=f+500.f;}
   float right=spread*200.f;right=right+f;float frequency[2]={f*(1.f/sr_),right*(1.f/sr_)};
   for(int ch=0;ch<2;ch++){
    float v=formantFeedback_[ch][b]*feedback;v=v+input[ch];float a=(1.f-frequency[ch])/(frequency[ch]+1.f);
    for(int step=0;step<4;step++){float&state=formantState_[ch][b][step%2];float y=state-a*v;state=a*y+v;v=y;}
    formantFeedback_[ch][b]=v;sum[ch]=v+sum[ch];
   }
  }
  l=(sum[0]*.25f)*wet+(1.f-wet)*input[0];r=(sum[1]*.25f)*wet+(1.f-wet)*input[1];
 }
 public:
 Phaser(){for(int i=0;i<256;i++){double s=std::sin(3.14159265358979323846*i/256);shapeTable[i]=float(std::round(s*s*1000)/1000);}for(int i=0;i<120;i++)freqTable[i]=float(440*std::pow(2.,(i+16-69)/12.));}
 bool configure(int mode,float sampleRate=48000){mode_=-1;stages_=0;if(mode<0||mode>8||!std::isfinite(sampleRate)||sampleRate<32000||sampleRate>192000)return false;mode_=mode;stages_=2*(mode+1);sr_=sampleRate;inverseRate_=1.f/sampleRate;return true;}
  // Live stage/mode switch (Native keeps allpass/formant states; measured 2026-11-15). No allocation.
 bool setMode(int mode){if(mode_<0||mode<0||mode>8)return false;mode_=mode;stages_=2*(mode+1);return true;}
 void reset(float phase=0){phase_=phase;feedback_[0]=feedback_[1]=0;for(auto&c:state_)for(auto&v:c)v=0;for(auto&ch:formantState_)for(auto&b:ch)for(float&v:b)v=0;for(auto&ch:formantFeedback_)for(float&v:ch)v=0;}
 float phase()const{return phase_;}
 void process(float&l,float&r,float freq,float fb,float spread,float rate,float depth,float wet){if(!stages_){l=r=0;return;}
  phase_+=rateHz(rate)*inverseRate_;if(phase_>1)phase_-=1;if(mode_>=6){formant(l,r,freq,fb,spread,depth,wet);return;}float lfo[2]={shape(phase_),shape(phase_+spread*.125f)},in[2]={l,r},out[2];
  for(int ch=0;ch<2;ch++){float f=cutoff(freq+((1-freq)*lfo[ch])*depth);float a=(1-f)/(1+f);float v=feedback_[ch]*(fb*1.9f-.95f)+in[ch];for(int s=0;s<stages_;s++){float y=state_[ch][s]-a*v;state_[ch][s]=v+a*y;v=y;}feedback_[ch]=v;out[ch]=in[ch]*(1-wet)+v*wet;}
  l=out[0];r=out[1];}
};
}



// ---- chorus.h ----

#include <algorithm>


#include <cmath>
namespace spirebridge {
// Chorus/Flanger FX node 18, slot 8 0x2ff0d0, modes 0..5: 0..3 = 1..4 voices sharing one LFO; 4/5 (branch 0x3002d0) = 3/4 voices
// (table row mode-2), each with its own LFO phase (node+0x3250+v*0x560) running at rateTable(rate*11*voicePhase[row][v]); mode 5 doubles the voice delays. chr_mode*999.99 = mode (setter 0x2fe1ca);
// chr_delay is converted by the setter through chorusDelayCurve (0x2fe1e1) - pass the host value, it is curved here.
// Per sample: phase (node+0x2cf0) += rate(table)/sr; lfo = sin^2 table; amount = curveB(depth)*0.24; R phase offset = curveA(wide)*0.25;
// pos = clamp(curve(delay) + 0.01 + lfo*amount, 0.01, 1); voice v reads its own L/R ring (N = int(sr*0.1)) at w - pos*sr*voiceDelay[mode][v]
// with the native 4-point Hermite; voices accumulate; ring[w] = acc*fb + in (acc = running sum incl. this voice), fb = (fbk*1.9-0.95)*scale[mode].
// Input to the rings is the hicut (SVF 0, 1.2) -> lowcut (SVF 2, 2.0) filtered signal; out = wet*sum + (1-wet)*dry.
// Mode6 J8: triangle LFO, two opposite-polarity short taps per channel and a post one-pole. Allocation-free after construction.
class Chorus {
 static constexpr int maxRing=19200;float ring_[2][4][maxRing]{};int w_[2][4]{};int n_=4800;int mode_=-1;float sr_=48000,phase_=0,vphase_[4]{},j8Low_[2]{},hicutControl_=1;ShaperFilter hicut_,lowcut_;
 static float lerp32(const float*t,float x){float u=x*31.f;int i=int(u);int j=i>=31?0:i+1;return t[i]+(t[j]-t[i])*(u-std::floor(u));}
 static float shape(float p){float u=p*255.f;int i=int(u);int j=i>=255?0:i+1;return chorusShape[i]+(chorusShape[j]-chorusShape[i])*(u-std::floor(u));}
 void lfoPos(float ph,float amount,float offset,float base,float&pl,float&pr)const{pl=shape(ph)*amount+base;pr=pl;if(offset!=0){float q=ph+offset;if(1.f<q)q+=-1.f;pr=shape(q)*amount+base;}pl=std::fmin(std::fmax(pl,.01f),1.f)*sr_;pr=std::fmin(std::fmax(pr,.01f),1.f)*sr_;}
 static float rateAt(float u){int i=int(u);int j=i>=11?0:i+1;return chorusRate[i]+(chorusRate[j]-chorusRate[i])*(u-std::floor(u));}
 float read(int ch,int v,float delaySamples,float&acc)const{const float*b=ring_[ch][v];double p=double(w_[ch][v])-double(delaySamples);if(p<0)p+=n_;int i=int(p);int im=i<=0?n_:i;int i1=i+1>=n_?0:i+1;int i2=i+2>=n_?0:i+2;
  float xm=b[im-1],x0=b[i],x1=b[i1],x2=b[i2];float t=float(p)-float(int(p));
  float c3=(x0-x1)*1.5f+(x2-xm)*.5f;float c2=x0*-2.5f+xm;c2=c2+(x1+x1);c2=c2+x2*-.5f;float y=(c3*t+c2)*t+(x1-xm)*.5f;y=y*t;acc=(x0+acc)+y;return acc;}
 float readNegative(int ch,int v,float displacement,float acc)const{
  const float*b=ring_[ch][v];double p=double(w_[ch][v])+double(displacement);if(p<0)p+=n_;int i=int(p),im=i<=0?n_:i,i1=i+1>=n_?0:i+1,i2=i+2>=n_?0:i+2;
  float xm=b[im-1],x0=b[i],x1=b[i1],x2=b[i2],t=float(p)-float(i);
  float c1=(xm-x1)*.5f,c2=x0*-2.5f+xm;c2=c2+(x1+x1);c2=x2*.5f-c2;
  float c3=(x1-x0)*1.5f+(xm-x2)*.5f;float y=c3*t+c2;y=y*t+c1;y=y*t;y=y-x0;return y+acc;
 }
 static float lookup(const float*t,int last,float u){int i=int(u),j=i>=last?0:i+1;return t[i]+(t[j]-t[i])*(u-std::floor(u));}
 void j8(float&l,float&r,float fl,float fr,float delay,float feedback,float rate,float depth,float wide,float wet,bool mappedDelay){
  float increment=1.f/sr_;increment=increment+increment;increment=increment*rate;float&phase=vphase_[0];phase=phase+increment;if(phase>1)phase=phase+-1.f;
  auto triangle=[](float p){return p>.5f?2.f-(p+p):p+p;};float left=triangle(phase)*depth,right=left;
  float offset=wide*.25f;if(offset!=0){float p=phase+offset;if(p>1)p=p+-1.f;right=triangle(p)*depth;}
  float d=std::max(mappedDelay?delay:lerp32(chorusDelayCurve,delay),.002f);d=d*(sr_*.06f);
  float a=left*-.5f;a=a+-.5f;float displacements[2][2]={{a*d,float(double(left)*.5-1.)*d},{0,0}};
  a=right*-.5f;a=a+-.5f;displacements[1][0]=float(double(a)-double(wide)*.05)*d;displacements[1][1]=float(double(right)*.5-(double(wide)*.05+1.))*d;
  float fb=feedback*1.9f;fb=fb+-.95f;float inputs[2]={fl,fr},sum[2]{};
  for(int ch=0;ch<2;ch++){
   read(ch,0,-displacements[ch][0],sum[ch]);ring_[ch][0][w_[ch][0]]=sum[ch]*fb+inputs[ch];w_[ch][0]=w_[ch][0]+1>=n_?0:w_[ch][0]+1;
   sum[ch]=readNegative(ch,1,displacements[ch][1],sum[ch]);ring_[ch][1][w_[ch][1]]=sum[ch]*fb+inputs[ch];w_[ch][1]=w_[ch][1]+1>=n_?0:w_[ch][1]+1;
  }
  float hz=lookup(fxSemitoneHz,119,hicutControl_*119.f);float coefficient=lookup(fxOnePoleCoef,1023,hz*((1.f/sr_)*1023.f));
  for(int ch=0;ch<2;ch++){float v=(sum[ch]-j8Low_[ch])*coefficient;v=v+j8Low_[ch];j8Low_[ch]=v;sum[ch]=v;}
  l=wet*sum[0]+(1.f-wet)*l;r=wet*sum[1]+(1.f-wet)*r;
 }
 public:
 // Native setChunk: rings zeroed; cursors/filters/LFO phases kept (PRESET_FX_RESET_2026-11-15.md). No allocation.
 // Live mode switch in place (rings, write cursors and LFO phases continue). No allocation.
 bool setMode(int mode){if(mode_<0||mode<0||mode>6)return false;mode_=mode;return true;}
 void clearRingsForPreset(){for(auto&side:ring_)for(auto&line:side)std::fill(std::begin(line),std::end(line),0.f);}
 bool configure(int mode,float hicut,float lowcut,float sampleRate=48000){mode_=-1;if(mode<0||mode>6||!std::isfinite(sampleRate)||sampleRate<32000||sampleRate>192000||int(sampleRate*.1f)>maxRing)return false;if(!hicut_.configure(hicut,0,1.2f,sampleRate)||!lowcut_.configure(lowcut,2,2.f,sampleRate))return false;mode_=mode;hicutControl_=hicut;sr_=sampleRate;n_=int(sampleRate*.1f);return true;}
 void setVoicePhase(int v,float p){if(v>=0&&v<4)vphase_[v]=p;}
 void reset(float phase=0,int writeIndex=0){phase_=phase;for(auto&q:vphase_)q=0;for(auto&q:j8Low_)q=0;for(int c=0;c<2;c++)for(int v=0;v<4;v++){w_[c][v]=writeIndex%n_;for(int i=0;i<n_;i++)ring_[c][v][i]=0;}hicut_.reset();lowcut_.reset();}
 float phase()const{return phase_;}
 float voicePhase(int v)const{return v>=0&&v<4?vphase_[v]:0;}
 int writeIndex()const{return w_[0][0];}
 static float mappedDelay(float knob){return lerp32(chorusDelayCurve,knob);}
 bool processControlled(float&l,float&r,float delay,float feedback,float rate,float depth,float wide,float high,float low,float wet){for(float v:{delay,feedback,rate,depth,wide,high,low,wet})if(!std::isfinite(v)||v<0||v>1)return false;if(!hicut_.configure(high,0,1.2f,sr_)||!lowcut_.configure(low,2,2.f,sr_))return false;hicutControl_=high;process(l,r,delay,feedback,rate,depth,wide,wet,true);return true;}
 void process(float&l,float&r,float delay,float feedback,float rate,float depth,float wide,float wet,bool mappedDelay=false){if(mode_<0){l=r=0;return;}
  float fl=l,fr=r;if(mode_==6){lowcut_.process(fl,fr);j8(l,r,fl,fr,delay,feedback,rate,depth,wide,wet,mappedDelay);return;}hicut_.process(fl,fr);lowcut_.process(fl,fr);
  float amount=lerp32(chorusCurveB,depth)*.24f,offset=lerp32(chorusCurveA,wide)*.25f;float base=(mappedDelay?delay:lerp32(chorusDelayCurve,delay))+.01f;
  const bool multi=mode_>=4;const int row=multi?mode_-2:mode_,voices=multi?mode_-1:mode_+1;float fb=(feedback*1.9f+-.95f)*chorusFeedbackScale[row];float al=0,ar=0;
  float pl=0,pr=0;if(!multi){phase_+=rateAt(rate*11.f)*(1.f/sr_);if(1.f<phase_)phase_+=-1.f;lfoPos(phase_,amount,offset,base,pl,pr);}
  for(int v=0;v<voices;v++){float vd=chorusVoiceDelay[row*4+v];if(multi){float&q=vphase_[v];q+=rateAt(rate*11.f*chorusVoicePhase[row*4+v])*(1.f/sr_);if(1.f<q)q+=-1.f;lfoPos(q,amount,offset,base,pl,pr);if(mode_>=5)vd=vd+vd;}
   read(0,v,pl*vd,al);ring_[0][v][w_[0][v]]=al*fb+fl;w_[0][v]=w_[0][v]+1>=n_?0:w_[0][v]+1;
   read(1,v,pr*vd,ar);ring_[1][v][w_[1][v]]=ar*fb+fr;w_[1][v]=w_[1][v]+1>=n_?0:w_[1][v]+1;}
  l=wet*al+(1.f-wet)*l;r=wet*ar+(1.f-wet)*r;}
};
}



// ---- delay.h ----

#include <algorithm>

#include <cmath>
#include <vector>
namespace spirebridge {
// Delay FX node 19, slot 8 0x301e90, tempo-synced and free-time paths. Per sample:
// LFO phase (node+0x26d0) += rate(table)/sr; m = (sin^2(phase)*0.02 - 0.01) * modulate;
// tL = clamp(step[idxL]/bpm + m, 0, 10) s, tR = clamp(step[idxR]/bpm - m, 0, 10) s; rings of N = int(12*sr) with linear read at w - t*sr;
// colour band-pass y' = lp1 - lp2 (lp1 += (y-lp1)*cA, lp2 += (lp1-lp2)*cB; cA/cB from colour via the semitone and one-pole tables);
// rings get in + fb*y' (pingpong cross-feeds; with wide >= 0.5 the summed input enters L only), then stereo width and the two-segment wet law (wet<0.7: in + 1.43*wet*y; else 3.3333*(1-wet)*in + y).
// The ring is allocated once in configure() (not on the audio thread). Free-time knobs are seconds before the native +.01s offset; the left/right operation order is preserved.
class Delay {
 std::vector<float> ring_[2];int n_=0,w_[2]{};float sr_=48000,phase_=0,lp1_[2]{},lp2_[2]{};
 static float lerpT(const float*t,int last,float u){int i=int(u);int j=i>=last?0:i+1;return t[i]+(t[j]-t[i])*(u-std::floor(u));}
 float coef(float hz)const{return lerpT(fxOnePoleCoef,1023,hz*(1023.f*(1.f/sr_)));}
 float semis(float s)const{return lerpT(fxSemitoneHz,119,s);}
 float tap(int ch,float t)const{float d=t*sr_;int n=int(d);int i0=w_[ch]-n;if(i0<0)i0+=n_;int i1=(i0>0?0:n_)+i0-1;float f=d-std::floor(d);const float*r=ring_[ch].data();return r[i0]+(r[i1]-r[i0])*f;}
 public:
 // Native setChunk: rings zeroed; cursors/filters/LFO phase kept (PRESET_FX_RESET_2026-11-15.md). No allocation.
 void clearRingsForPreset(){for(auto&r:ring_)std::fill(r.begin(),r.end(),0.f);}
 bool configure(float sampleRate=48000){if(!std::isfinite(sampleRate)||sampleRate<32000||sampleRate>192000)return false;sr_=sampleRate;n_=int(sampleRate*12.f);for(auto&r:ring_)r.assign(size_t(n_),0.f);return true;}
 void reset(float phase=0,int writeL=0,int writeR=0){phase_=phase;w_[0]=writeL;w_[1]=writeR;for(auto&r:ring_)std::fill(r.begin(),r.end(),0.f);lp1_[0]=lp1_[1]=lp2_[0]=lp2_[1]=0;}
 float phase()const{return phase_;}
 int writeIndex(int channel)const{return channel>=0&&channel<2?w_[channel]:0;}
 // stepL/stepR: synced step indices (0..20); bpm: host tempo; controls are the smoothed per-sample values.
 void process(float&l,float&r,int stepL,int stepR,float bpm,bool pingpong,float rate,float feedback,float wide,float modulate,float colour,float wet,bool sync=true,float freeLeft=0,float freeRight=0){if(!n_){l=r=0;return;}
  phase_+=lerpT(chorusRate,11,rate*11.f)*(1.f/sr_);if(1.f<phase_)phase_+=-1.f;float m=(lerpT(chorusShape,255,phase_*255.f)*.02f+-.01f)*modulate;
  float inv=1.f/bpm;float leftTime,rightTime;if(sync){leftTime=delayStep[stepL]*inv+m;rightTime=delayStep[stepR]*inv-m;}else{leftTime=m+.01f;leftTime=leftTime+freeLeft;rightTime=freeRight-m;rightTime=rightTime+.01f;}float tL=std::fmin(std::fmax(leftTime,0.f),10.f),tR=std::fmin(std::fmax(rightTime,0.f),10.f);
  float y[2]={tap(0,tL),tap(1,tR)};float cA,cB;
  if(colour<.49f){cB=coef(semis(colour*-95.2f+47.6f));cA=coef(semis(colour*166.6f+35.7f));}
  else if(double(colour)<.51){cA=coef(20000.f);cB=coef(20.f);}
  else{cB=coef(semis(colour*166.6f+-83.3f));cA=coef(semis(colour*-47.6f+142.8f));}
  for(int c=0;c<2;c++){lp1_[c]=(y[c]-lp1_[c])*cA+lp1_[c];lp2_[c]=(lp1_[c]-lp2_[c])*cB+lp2_[c];y[c]=lp1_[c]-lp2_[c];}
  float in[2]={l,r};if(pingpong&&!(.5f<=wide)){ring_[0][size_t(w_[0])]=feedback*y[1]+in[0];ring_[1][size_t(w_[1])]=feedback*y[0]+in[1];}
  else if(pingpong){ring_[0][size_t(w_[0])]=(feedback*y[1]+in[0])+in[1];ring_[1][size_t(w_[1])]=feedback*y[0];} /* 0x302980: mono input into L only */
  else{ring_[0][size_t(w_[0])]=feedback*y[0]+in[0];ring_[1][size_t(w_[1])]=feedback*y[1]+in[1];}
  for(int c=0;c<2;c++)w_[c]=w_[c]+1>=n_?0:w_[c]+1;
  float a,b;if(pingpong){float k=std::fabs(wide+wide+-1.f)*.5f;a=.5f-k;b=k+.5f;}else{a=1.f-wide;b=wide;}float yl=a*y[1]+b*y[0],yr=a*y[0]+b*y[1];
  auto mix=[&](float x,float v){return wet<.7f?wet*1.43f*v+x:(3.3333001f-wet*3.3333001f)*x+v;};l=mix(in[0],yl);r=mix(in[1],yr);}
};
}



// ---- reverb.h ----

#include <algorithm>
#include <array>
#include <vector>
#include <cmath>
#include <cstdint>

// ---- xcomp.h ----

#include <cmath>
#include <algorithm>
// Measured Spire 1.5.10 multiband compressor; rate preparation is off RT.
// Raw control curve is shared across presets; source/smoothing/gating belongs to the owner.
// No native plugin code is called by this implementation.
struct XComp {
 struct Filter {
  float x1[2]{},x2[2]{},y1[2]{},y2[2]{};
  void run(float&l,float&r,const float*c){float in[2]={l,r};for(int ch=0;ch<2;ch++){float s=in[ch]*c[0];float v=x1[ch]*c[1]+s;v=x2[ch]*c[2]+v;float fb=y1[ch]*c[3]+y2[ch]*c[4];float y=v-fb;x2[ch]=x1[ch];x1[ch]=in[ch];y2[ch]=y1[ch];y1[ch]=y;in[ch]=y;}l=in[0];r=in[1];}
 } split[8];
 struct Detector {float peak=0,smooth=0,raw=0;double attack=0,release=0;
  Detector(double a,double r){configure(float(a),float(r),48000);}
  void configure(float a,float r,float rate){float attackSamples=a*rate,releaseSamples=r*rate;attack=std::exp(-1000./double(attackSamples));release=std::exp(-1000./double(releaseSamples));peak=smooth=raw=0;}
  void run(float&l,float&r,float pre,float post,float threshold,float strength,bool upward){
   l*=pre;r*=pre;float input;
   if(upward){input=std::abs((l+r)*.5f);raw=input;}else{input=std::abs((l+r)*.9700000286102295f);raw=(input-raw)*.009999999776482582f+raw;input=raw;}
   if(input>peak)peak=input;else peak=float((double(peak)-double(input))*release+double(input));
   smooth=float((double(smooth)-double(peak))*attack+double(peak));
   float e=upward?peak:smooth;double gain=1;
   if((upward&&e<threshold)||(!upward&&e>threshold)) {float denominator=(e-threshold)*strength+threshold;gain=double(threshold/denominator);}
   gain*=double(post);l=float(double(l)*gain);r=float(double(r)*gain);
  }
 } up[3]={{15.936,70.5},{7.304,70.5},{15.,60.}},down[3]={{15.936,70.5},{7.304,70.5},{15.,60.}};
 float control=.05f;
 static constexpr float LP88[5]={3.311198815936223e-5f,6.622397631872445e-5f,3.311198815936223e-5f,-1.9826788902282715f,.9828112721443176f};
 static constexpr float HP88[5]={.9913725256919861f,-1.9827450513839722f,.9913725256919861f,-1.9826788902282715f,.9828112721443176f};
 static constexpr float LP2500[5]={.02129383198916912f,.04258766397833824f,.02129383198916912f,-1.519790530204773f,.60496586561203f};
 static constexpr float HP2500[5]={.7811890840530396f,-1.562378168106079f,.7811890840530396f,-1.519790530204773f,.60496586561203f};
 static constexpr float CURVE[32]={0,.0027f,.0056f,.0087f,.012f,.0156f,.0197f,.0242f,.0294f,.0352f,.0418f,.0493f,.0579f,.0677f,.0789f,.0918f,.1064f,.1231f,.1422f,.1642f,.1895f,.2184f,.2517f,.2902f,.3346f,.3866f,.4473f,.5188f,.6042f,.708f,.8367f,1};
 float coefficients_[4][5]{};
 // Native promotes float frequency/BW, then calculates double RBJ bandwidth
 // coefficients and normalizes in double before the final float store.
 static void crossover(float*out,float rate,float frequency,bool high){
  double w=double(frequency)*6.283185307179586;w/=double(rate);
  double sine=std::sin(w),cosine=std::cos(w);double alpha=2.*0.34657359027997264;alpha*=w;alpha/=sine;alpha=std::sinh(alpha)*sine;
  double numerator=high?1.+cosine:1.-cosine,b0=numerator*.5,b1=high?-numerator:numerator;
  double inv=1./(alpha+1.);out[0]=float(b0*inv);out[1]=float(b1*inv);out[2]=float(b0*inv);out[3]=float((cosine*-2.)*inv);out[4]=float((1.-alpha)*inv);
 }
 XComp(){prepare(48000);}
 bool prepare(float rate){
  if(!std::isfinite(rate)||rate<32000||rate>192000)return false;
  crossover(coefficients_[0],rate,88.3f,false);crossover(coefficients_[1],rate,88.3f,true);crossover(coefficients_[2],rate,2500.f,false);crossover(coefficients_[3],rate,2500.f,true);
  for(auto&f:split)f=Filter{};constexpr float a[]={15.936f,7.304f,15.f},r[]={70.5f,70.5f,60.f};
  for(int i=0;i<3;i++){up[i].configure(a[i],r[i],rate);down[i].configure(a[i],r[i],rate);}return true;
 }
 const float*coefficients(int band)const{return band>=0&&band<4?coefficients_[band]:nullptr;}
 void process(float&l,float&r){
  float p=std::clamp(control,0.f,1.f)*31;int idx=std::min(30,int(p));float curve=CURVE[idx]+(CURVE[idx+1]-CURVE[idx])*(p-idx);
  float ll=l,lr=r,ml=l,mr=r,hl=l,hr=r;
  split[0].run(ll,lr,coefficients_[0]);split[1].run(ll,lr,coefficients_[0]);
  split[2].run(ml,mr,coefficients_[1]);split[3].run(ml,mr,coefficients_[1]);split[4].run(ml,mr,coefficients_[2]);split[5].run(ml,mr,coefficients_[2]);
  split[6].run(hl,hr,coefficients_[3]);split[7].run(hl,hr,coefficients_[3]);
  up[0].run(ll,lr,2.455761f,1,.00912f,.760192f*curve,true);down[0].run(ll,lr,1,6.821032f,.020417f,.985008f*curve,false);
  up[1].run(ml,mr,2.455761f,1,.008128f,.760192f*curve,true);down[1].run(ml,mr,1,2.927525f,.030549f,.985008f*curve,false);
  up[2].run(hl,hr,2.819701f,1,.02884f,.760192f*curve,true);down[2].run(hl,hr,1,3.0653801f,.016788f,curve,false);
  float gain=curve*.5f+.25f;l=((ll+ml)+hl)*gain;r=((lr+mr)+hr)*gain;
 }
};



namespace spirebridge {
// Plate reverb FX node 20, slot 8 0x3037a0, modes 0/1, prepared sample rate. Generalised from the earlier single-preset Plate1 reconstruction
// (engine/src/reverb.h): decay -> tank feedback via DECAY (table 0x15cc5e0), wet via WET (0x15cc6e0) and the two-segment law
// (wet<0.7: in + 1.43*WET*w, else 3.3333*(1-WET)*in + w, as in the delay node). Damping, input band, colour biquads and
// pre-delay are configurable. Mode1 adds fourteen output taps of the common tank, and width crossmixes wet channels.
// The four RandomRamp modulators are global in Spire; their phase depends on the frames processed since load (advance()).
// All buffers below are live delay states initialized to zero; no impulse response is stored.
class Reverb {
 public:
 struct RandomRamp {
  uint32_t a=0x67452301u,b=0xefcdab89u;float phase=0,step,base=0,difference=0,value=0;
  RandomRamp(float frequency):step((1.f/48000.f)*frequency){}
  float next(){phase+=step;if(phase>1){phase-=1;base=value;float random=float(int32_t(b))*2.3283064365386962890625e-10f;a^=b;b+=a;difference=(.5f-base)+random;}value=phase*difference+base;return value;}
 } random[4]={{3},{1},{4},{12}};
 struct Delay {
  // Physical storage holds only the longest required delay. Keep a separate
  // sample-rate-sized virtual cursor to preserve native interpolation rounding/wrap.
  std::vector<float> data;int N=0,pos=0,virtualPos=0,virtualN=48000;
  void init(int capacity,int frames,int sampleRate=48000){virtualN=sampleRate;N=capacity;data.assign(N,0.f);pos=frames%N;virtualPos=frames%virtualN;}
  float integer(float input,int length){int j=pos-length;if(j<0)j+=N;float out=data[j];data[pos]=input;if(++pos==N)pos=0;return out;}
  float allpass(float input,int length){int j=pos-length;if(j<0)j+=N;float out=input*.5f+data[j];data[pos]=input+out*(-.5f);if(++pos==N)pos=0;return out;}
  struct Cubic {float sample,correction;};
  Cubic cubic(float input,float offset){double p=double(virtualPos)+double(offset);if(p<0)p+=virtualN;int nativeJ=int(p),lag=virtualPos-nativeJ;if(lag<0)lag+=virtualN;
   int j=pos-lag;if(j<0)j+=N;int jm=j==0?N-1:j-1,j1=j+1>=N?0:j+1,j2=j+2>=N?j+2-N:j+2;
   if(nativeJ==virtualN-1)j2=j1;
   float ym=data[jm],y0=data[j],y1=data[j1],y2=data[j2];float t=float(p)-float(nativeJ);
   float c3=(y2-ym)*.5f+(y0-y1)*1.5f;
   float c2=((-2.5f*y0+ym)+(y1+y1))+y2*(-.5f);
   float part=((c3*t+c2)*t+(y1-ym)*.5f)*t;
   data[pos]=input;if(++pos==N)pos=0;if(++virtualPos==virtualN)virtualPos=0;return {y0,part};
  }
 } early[6],diffuser[4],tankAP[4],tankDelay[4],outputTap[14];
 float sr_=48000,colourCoefficients_[2][5]{};
 static void prepareColourCoefficients(float sr,float (&out)[2][5]){constexpr double frequency[2]={69115.03837897544,2513.2741228718346},numerator[2]={.039528470752104736,.6175774625732265},denominator[2]={.3952847075210475,.9787943162497149};for(int b=0;b<2;b++){double w=(1./double(sr))*frequency[b],s=std::sin(w);float b0=float(1+s*numerator[b]),b1=float(-2*std::cos(w)),b2=float(1-s*numerator[b]),a0=float(1+s*denominator[b]),a2=float(1-s*denominator[b]);float inverse=1.f/a0;out[b][0]=b0*inverse;out[b][1]=b1*inverse;out[b][2]=b2*inverse;out[b][3]=b1*inverse;out[b][4]=a2*inverse;}}
 float decayControl_=0,wetControl_=0,colourControl_=0,dampControl_=0;bool controlledReady_=false;int mode_=0;float width_=1;int outputTapLengths_[14]{};
 XComp::Filter colourOut[2];float low=0,high=0,damped[2]{},rightTail=0;
 float scale,feedback,wetGain,damping=.869367241859436f,bandLow=.9652500152587890625f,bandHigh=.02812196873128414f;std::array<int,6> earlyLengths{};std::array<int,4> diffuserLengths{},tankLengths{};float baseDelay[4]{};
 static constexpr float DECAY[32]={0,.1225f,.2279f,.3184f,.3967f,.4651f,.5247f,.5773f,.6242f,.6654f,.7026f,.7355f,.7652f,.792f,.8159f,.8375f,.857f,.8747f,.8907f,.9052f,.9183f,.9302f,.9409f,.9506f,.9594f,.9673f,.9744f,.9808f,.9864f,.9915f,.996f,1};
 static constexpr float WET[32]={0,.011f,.0226f,.0349f,.048f,.0619f,.0769f,.0929f,.1099f,.128f,.1475f,.1682f,.1905f,.2143f,.2398f,.2673f,.2968f,.3284f,.3624f,.399f,.4379f,.4798f,.5242f,.5712f,.6208f,.6725f,.7259f,.7805f,.8358f,.8912f,.946f,1};
 static float curve(const float*t,float p){float v=p*31;int i=int(v);if(i>30)i=30;return t[i]+(t[i+1]-t[i])*(v-i);}
 float wetCurve=0;
 // Constructed off the audio thread (allocates the delay lines).
 // frames: frames this node processed before the first process() call (sets modulator phases and ring cursors).
 static float lerpT(const float*t,int last,float u){int i=int(u);int j=i>=last?0:i+1;return t[i]+(t[j]-t[i])*(u-std::floor(u));}
 float coef(float hz)const{return lerpT(fxOnePoleCoef,1023,hz*(1023.f*(1.f/sr_)));}
 // colour (0x3042ee): input band = one-pole lowpass bandLow minus one-pole lowpass bandHigh.
 void setColour(float c){if(c<.49f){bandLow=coef(lerpT(fxSemitoneHz,119,c*238.f));bandHigh=lerpT(fxOnePoleCoef,1023,83355.9453125f*(1.f/sr_));}else if(double(c)<.51){bandLow=coef(20000.f);bandHigh=lerpT(fxOnePoleCoef,1023,83355.9453125f*(1.f/sr_));}else{bandLow=coef(20000.f);bandHigh=coef(lerpT(fxSemitoneHz,119,c*190.4f+-71.4f));}}
 // damping (0x304ae5): s = 119 - 119*curve(damp) (computed through the negated fraction as natively), coefficient = coef(semitoneHz(s)).
 void setDamp(float d){float x=d*31.f;int i=int(x);int j=i>=31?0:i+1;float t=(float(i)-x)*(reverbDampCurve[j]-reverbDampCurve[i])-reverbDampCurve[i];damping=coef(lerpT(fxSemitoneHz,119,t*119.f+119.f));}
 // pre-delay (0x304520): ring of 32*sr frames after the input band; synced: d = sr*step[idx]/bpm, else d = sr*pretime (off at 0);
 // linear read at w - d, the cursor advances every frame.
 std::vector<float> pre_;int preW_=0;bool preSync_=false;int preStep_=0;float preBpm_=110,preTime_=0;
 void setPreDelay(bool sync,int step,float bpm,float pretime){preSync_=sync;preStep_=step;preBpm_=bpm;preTime_=pretime;}
 explicit Reverb(float decay,float wet,int frames,float colour=.65f,float damp=.15f,int mode=0,float width=1,bool controlled=false,float sampleRate=48000):sr_(sampleRate),decayControl_(decay),wetControl_(wet),colourControl_(colour),dampControl_(damp),controlledReady_(controlled),mode_(mode),width_(width){
  prepareColourCoefficients(sr_,colourCoefficients_);constexpr float frequencies[4]={3,1,4,12};for(int i=0;i<4;i++)random[i].step=(1.f/sr_)*frequencies[i];
  pre_.assign(size_t(sr_*32),0.f);preW_=frames%int(sr_*32);
  setColour(colour);setDamp(damp);
  for(int n=0;n<frames;n++)for(auto&r:random)r.next();
  feedback=curve(DECAY,decay);wetCurve=curve(WET,wet);wetGain=wetCurve*1.4299999475479126f;computeLengths();
  // Native-control path: capacities cover both modes (mode0 doubles the scale) so setMode() needs no allocation.
  const float big=3.360101997085695e-5f*2.f*sr_,cap=controlled?big:scale;const int er[6]={100,2000,2200,2400,3400,5000},di[4]={142,107,379,227},ap[4]={672,1800,908,2656};
  for(int i=0;i<6;i++)early[i].init(controlled?int(std::ceil((cap*er[i])*.5f))+1:earlyLengths[i]+1,frames,int(sr_));
  for(int i=0;i<4;i++){diffuser[i].init(int(di[i]*cap)+1,frames,int(sr_));tankAP[i].init(int(ap[i]*cap)+1,frames,int(sr_));}
  const int margin[4]={50,90,5,20};for(int i=0;i<4;i++)tankDelay[i].init(int(std::ceil(baseDelay[i]+margin[i]))+4,frames,int(sr_));
  if(mode_==1||controlled){const int taps[14]={266,2974,1913,1996,1990,187,1066,353,3627,1218,2673,2111,335,121};const float tapScale=controlled?big:scale;for(int i=0;i<14;i++)outputTap[i].init(int(float(taps[i])*tapScale)+1,frames,int(sr_));}
 }
 void computeLengths(){scale=(3.360101997085695e-5f*(mode_==0?2.f:1.f))*sr_;const int er[6]={100,2000,2200,2400,3400,5000},di[4]={142,107,379,227},ap[4]={672,1800,908,2656};
  float earlyScale=(feedback*.8999999761581421f+.10000000149011612f)*scale;for(int i=0;i<6;i++)earlyLengths[i]=int((earlyScale*er[i])*.5f);
  for(int i=0;i<4;i++){diffuserLengths[i]=int(di[i]*scale);tankLengths[i]=int(ap[i]*scale);}
  float inverseModeScale=mode_==0?.5f:1.f;float shortScale=(.2f*scale)*inverseModeScale,longScale=(.5f*scale)*inverseModeScale;
  baseDelay[0]=4453.f*shortScale;baseDelay[1]=3720.f*longScale;baseDelay[2]=4217.f*shortScale;baseDelay[3]=3163.f*longScale;
  const int taps[14]={266,2974,1913,1996,1990,187,1066,353,3627,1218,2673,2111,335,121};for(int i=0;i<14;i++)outputTapLengths_[i]=int(float(taps[i])*scale);}
 // Live mode switch (native-control path only: capacities prepared for both modes). Native keeps ring history and cursors
 // (measured 2026-11-15; clearing diverges at once). No allocation.
 bool setMode(int mode){if(!controlledReady_||mode<0||mode>1)return false;mode_=mode;computeLengths();return true;}
 // The early-reflection rings must hold maximum decay history before audio starts.
 bool processControlled(float&l,float&r,float pretime,float decay,float damp,float colour,float width,float wet){if(!controlledReady_)return false;for(float v:{pretime,decay,damp,colour,width,wet})if(!std::isfinite(v)||v<0||v>1)return false;
  preTime_=pretime;if(decay!=decayControl_){decayControl_=decay;feedback=curve(DECAY,decay);float earlyScale=(feedback*.8999999761581421f+.10000000149011612f)*scale;constexpr int er[6]={100,2000,2200,2400,3400,5000};for(int i=0;i<6;i++)earlyLengths[i]=int((earlyScale*er[i])*.5f);}if(damp!=dampControl_){dampControl_=damp;setDamp(damp);}if(colour!=colourControl_){colourControl_=colour;setColour(colour);}width_=width;if(wet!=wetControl_){wetControl_=wet;wetCurve=curve(WET,wet);wetGain=wetCurve*1.4299999475479126f;}process(l,r);return true;}
 // Native setChunk (measured modes0/1, 48k): zeroes all ring buffers (mode1 adds 14 output taps) synchronously; cursors, filter/modulator states and pre-delay ring persist. No allocation.
 void clearRingsForPreset(){for(auto*set:{early+0,diffuser+0,tankAP+0,tankDelay+0,outputTap+0}){int count=set==early?6:set==outputTap?14:4;for(int i=0;i<count;i++)std::fill(set[i].data.begin(),set[i].data.end(),0.f);}}
 int preWriteIndex()const{return preW_;}
 void process(float&l,float&r){
  float noise[4];for(int i=0;i<4;i++)noise[i]=random[i].next();
  float input=(r+l)*.5f;low=(input-low)*bandLow+low;high=(low-high)*bandHigh+high;input=low-high;
  {const int n=int(pre_.size());bool on=preSync_||!(preTime_==0.f);if(on){pre_[size_t(preW_)]=input;float d=preSync_?sr_*delayStep[preStep_]/preBpm_:sr_*preTime_;int i0=preW_-int(d);if(i0<0)i0+=n;int i1=(i0>0?0:n)+i0-1;float f=d-std::floor(d);input=pre_[size_t(i0)]+(pre_[size_t(i1)]-pre_[size_t(i0)])*f;}preW_=preW_+1>=n?0:preW_+1;}
  if(mode_==0){
  float e[6];for(int i=0;i<6;i++)e[i]=early[i].integer(input,earlyLengths[i]);
  float sum=e[2]*.30000001192092896f+e[1]*.20000000298023224f;sum=e[3]*.5f+sum;sum=e[4]*.800000011920929f+sum;sum=e[5]*.6000000238418579f+sum;input=sum+(e[0]*.10000000149011612f+input);
  }
  for(int i=0;i<4;i++)input=diffuser[i].allpass(input,diffuserLengths[i]);
  float a=tankAP[0].allpass(rightTail*feedback+input,tankLengths[0]);
  float mod4=noise[2]*50.f;auto d=tankDelay[0].cubic(a,-(mod4+baseDelay[0]));
  damped[0]=((d.sample-damped[0])+d.correction)*damping+damped[0];
  float b=tankAP[1].allpass(damped[0]*feedback,tankLengths[1]);
  auto tail=tankDelay[1].cubic(b,(noise[1]*(-40.f)-baseDelay[1])+mod4);float leftTail=tail.correction+tail.sample;
  float c=tankAP[2].allpass(leftTail*feedback+input,tankLengths[2]);
  auto dr=tankDelay[2].cubic(c,noise[0]*(-5.f)-baseDelay[2]);
  damped[1]=((dr.sample-damped[1])+dr.correction)*damping+damped[1];
  float dd=tankAP[3].allpass(feedback*damped[1],tankLengths[3]);
  auto end=tankDelay[3].cubic(dd,noise[3]*(-20.f)-baseDelay[3]);rightTail=end.correction+end.sample;
  #ifdef SPIREBRIDGE_REVERB_TRACE
  SPIREBRIDGE_REVERB_TRACE(a,damped[0],b,c,damped[1],dd);
#endif
  float wl,wr;if(mode_==1){float taps[14],input[14]={c,c,damped[1],dd,a,damped[0],b,a,a,damped[0],b,c,damped[1],dd};for(int i=0;i<14;i++)taps[i]=outputTap[i].integer(input[i],outputTapLengths_[i]);
   float pl=taps[0]+taps[1];pl=pl+taps[3];float nl=taps[2]+taps[4];nl=nl+taps[5];nl=nl+taps[6];wl=(pl-nl)*.6000000238418579f;
   float pr=taps[7]+taps[8];pr=pr+taps[10];float nr=taps[9]+taps[11];nr=nr+taps[12];nr=nr+taps[13];wr=(pr-nr)*.6000000238418579f;
  }else{wl=(b+damped[0])*.6000000238418579f;wr=(dd+damped[1])*.6000000238418579f;}
  colourOut[0].run(wl,wr,colourCoefficients_[0]);colourOut[1].run(wl,wr,colourCoefficients_[1]);
  float side=width_*.5f,other=.5f-side,same=.5f+side;float ml=other*wr;ml=same*wl+ml;float mr=other*wl;mr=same*wr+mr;wl=ml;wr=mr;
  if(wetCurve<.7f){l+=wl*wetGain;r+=wr*wetGain;}else{float k=3.3333001f-wetCurve*3.3333001f;l=l*k+wl;r=r*k+wr;}
 }
};
}




// ---- output_compensation.h ----

#include <cmath>
namespace spirebridge {
// Native node22 slot12 (0x2e1b90): fixed Warm and Soft correction filters.
// Independent physical RBJ coefficient calculation; configure off the audio thread.
class OutputCompensation {
 XComp::Filter filters_[4];float coefficients_[4][5]{};bool warm_=false,soft_=false,valid_=false;
 static void coefficients(float*out,int mode,double hz,double q,double db,double sr){
  double w=hz*6.283185307179586/sr,c=std::cos(w),s=std::sin(w),alpha=s/(q+q),A=std::exp2(db*.08304820237218406);
  double b0,b1,b2,a0,a1,a2;
  if(mode==0||mode==1){b0=(1+(mode==1?c:-c))*.5;b1=mode==1?-(1+c):1-c;b2=b0;a0=1+alpha;a1=-2*c;a2=1-alpha;}
  else if(mode==6){b0=1+alpha*A;b1=-2*c;b2=1-alpha*A;a0=1+alpha/A;a1=b1;a2=1-alpha/A;}
  else{double sum=A+1,diff=A-1,dc=diff*c,sc=sum*c,beta=(std::sqrt(A)/q)*s;
   b0=(sum-dc+beta)*A;b1=(diff-sc)*(A+A);b2=(sum-dc-beta)*A;a0=sum+dc+beta;a1=(diff+sc)*-2;a2=sum+dc-beta;}
  // Native LP/HP retain double unnormalized coefficients; peak/shelf round them first.
  double inv=mode<6?1/a0:1/double(float(a0));double values[5]={b0,b1,b2,a1,a2};for(int i=0;i<5;i++)out[i]=float((mode<6?values[i]:double(float(values[i])))*inv);
 }
 public:
 bool configure(bool warm,bool soft,float sr=48000){valid_=false;if(!std::isfinite(sr)||sr<44100||sr>192000)return false;
  coefficients(coefficients_[0],1,5,.23022900521755219,-20,sr);
  coefficients(coefficients_[1],7,68.15220642089844,.23562240600585938,7.754159450531006,sr);
  coefficients(coefficients_[2],6,15657.9052734375,.37617751955986023,1.171185851097107,sr);
  coefficients(coefficients_[3],0,18848.185546875,.23022900521755219,-20,sr);
  warm_=warm;soft_=soft;valid_=true;return true;
 }
 void reset(){for(auto&f:filters_)f=XComp::Filter{};}
 bool passThrough()const{return valid_&&!warm_&&!soft_;} /* process() leaves samples unchanged */
 void process(float&l,float&r){if(!valid_){l=r=0;return;}if(warm_){filters_[0].run(l,r,coefficients_[0]);filters_[1].run(l,r,coefficients_[1]);}if(soft_){filters_[2].run(l,r,coefficients_[2]);filters_[3].run(l,r,coefficients_[3]);}}
};
}







#include <memory>
namespace spirebridge {
// Diagnostic alignment fields plus an explicit constructor-control policy. Zero
// phase is the independent default; nativeControlStartup models all shared FX base ramps.
// Historical stationary diagnostics may provide their own post-warm alignment.
struct PostChainStart {
 float phaserPhase=0,chorusPhase=0,chorusVoicePhase[4]{},delayPhase=0;
 int chorusWrite=0,delayWriteL=0,delayWriteR=0,shaperCounter=0,reverbFrames=0;bool nativeControlStartup=false;
};
// One shared instance AFTER voice summation. Native callback0x32c8f0 order:
// PhaserPre -> Shaper -> PhaserPost -> Chorus -> EQ -> XComp -> Warm/Soft
// -> Delay -> Reverb -> output transfer/Boost. Native-start FX110..144 and shared
// EQ/volume vectors are supported; Warm/Soft flags remain stationary. Non48k currently permits EQ/XComp/output only.
// prepare() allocates/resets off the audio thread. process() is allocation-free.
// This module alone does not connect VoiceEngine or establish automation/lifecycle parity.
struct SharedPostModulation {const PreparedMatrix*matrix=nullptr;const MatrixSources*sources=nullptr;};
class SharedPostChain {
 float p_[714]{};bool valid_=false;ParameterSmoother volumeS_;bool volumeEdited_=false;ParameterSmoother eqS_[9];bool eqEdited_=false;float bpm_=110,rate_=48000;Shaper shaper_;Phaser phaser_;
 std::unique_ptr<Chorus> chorus_;Delay delay_;std::unique_ptr<Reverb> reverb_;
 bool nativeControls_=false,phaserReady_=false,shaperReady_=false,delayReady_=false;ParameterSmoother phaserS_[6],shaperS_[6],chorusS_[8],delayS_[8],reverbS_[6],xcompS_;float effectMod_[8][256]{},controlScratch_[256]{};Equalizer eq_;EqualizerSettings eqBase_;XComp xcomp_;OutputCompensation correction_;MasterOutput master_;
 static int choice(float x){return int(x*999.98999f);}static bool flag(float x){return int(x*1.99f)!=0;}
 bool active(int wet,int mute)const{return p_[wet]>0&&!flag(p_[mute]);}
 bool effectControls(int target,ParameterSmoother*sm,int count,int n,const SharedPostModulation*context,const float**controls){const auto*m=context?context->matrix:nullptr;for(int k=0;k<count;k++){controls[k]=sm[k].process(n,rate_);if(m&&m->count(target+k)){if(!context->sources||context->sources->frames!=n||!evaluateModulationVectorPrepared(controls[k],effectMod_[k],controlScratch_,256,matrix_curve_type[target+k],m->routes(target+k),m->count(target+k),*context->sources,true))return false;controls[k]=effectMod_[k];}}return true;}
 bool phaser(float*l,float*r,int n,const SharedPostModulation*context){const auto*m=context?context->matrix:nullptr;bool wetRoute=m&&m->count(121);if(flag(p_[707])||(!active(256,707)&&!wetRoute))return true;if(!phaserReady_)return false;
  if(!nativeControls_){if(m)for(int k=116;k<=121;k++)if(m->count(k))return false;for(int i=0;i<n;i++)phaser_.process(l[i],r[i],p_[251],p_[252],p_[253],p_[254],p_[255],p_[256]);return true;}
  const float*controls[6];if(!effectControls(116,phaserS_,6,n,context,controls))return false;for(int i=0;i<n;i++)phaser_.process(l[i],r[i],controls[0][i],controls[1][i],controls[2][i],controls[3][i],controls[4][i],controls[5][i]);return true;}
 bool shaper(float*l,float*r,int n,const SharedPostModulation*context){const auto*m=context?context->matrix:nullptr;bool wetRoute=m&&m->count(115);if(flag(p_[706])||(!active(248,706)&&!wetRoute))return true;if(!shaperReady_)return false;
  if(!nativeControls_){if(m)for(int k=110;k<=115;k++)if(m->count(k))return false;shaper_.processBlock(l,r,n,p_[243],p_[248],p_[244],p_[245]);return true;}
  const float*controls[6];return effectControls(110,shaperS_,6,n,context,controls)&&shaper_.processBlockControlled(l,r,n,controls);}
 bool chorus(float*l,float*r,int n,const SharedPostModulation*context){const auto*m=context?context->matrix:nullptr;bool wetRoute=m&&m->count(129);if(flag(p_[708])||(!active(266,708)&&!wetRoute))return true;if(!chorus_)return false;
  if(!nativeControls_){if(m)for(int k=122;k<=129;k++)if(m->count(k))return false;for(int i=0;i<n;i++)chorus_->process(l[i],r[i],p_[258],p_[260],p_[261],p_[262],p_[263],p_[266]);return true;}
  const float*controls[8];if(!effectControls(122,chorusS_,8,n,context,controls))return false;for(int i=0;i<n;i++)if(!chorus_->processControlled(l[i],r[i],controls[0][i],controls[1][i],controls[2][i],controls[3][i],controls[4][i],controls[5][i],controls[6][i],controls[7][i]))return false;return true;}
 bool delay(float*l,float*r,int n,const SharedPostModulation*context){const auto*m=context?context->matrix:nullptr;bool wetRoute=m&&m->count(137);if(flag(p_[709])||(!active(278,709)&&!wetRoute))return true;if(!delayReady_)return false;
  if(!nativeControls_){if(m)for(int k=130;k<=137;k++)if(m->count(k))return false;for(int i=0;i<n;i++)delay_.process(l[i],r[i],choice(p_[269]),choice(p_[270]),bpm_,flag(p_[271]),p_[273],p_[274],p_[275],p_[276],p_[277],p_[278],flag(p_[272]),p_[267],p_[268]);return true;}
  const float*controls[8];if(!effectControls(130,delayS_,8,n,context,controls))return false;for(int i=0;i<n;i++)delay_.process(l[i],r[i],choice(p_[269]),choice(p_[270]),bpm_,flag(p_[271]),controls[6][i],controls[2][i],controls[4][i],controls[5][i],controls[3][i],controls[7][i],flag(p_[272]),controls[0][i],controls[1][i]);return true;}
 bool reverb(float*l,float*r,int n,const SharedPostModulation*context){const auto*m=context?context->matrix:nullptr;bool wetRoute=m&&m->count(143);if(flag(p_[710])||(!active(287,710)&&!wetRoute))return true;if(!reverb_)return false;
  if(!nativeControls_){if(m)for(int k=138;k<=143;k++)if(m->count(k))return false;for(int i=0;i<n;i++)reverb_->process(l[i],r[i]);return true;}
  // Native colour and width smoothers advance twice; matrix consumes the second buffer.
  reverbS_[3].process(n,rate_);reverbS_[4].process(n,rate_);const float*controls[6];if(!effectControls(138,reverbS_,6,n,context,controls))return false;for(int i=0;i<n;i++)if(!reverb_->processControlled(l[i],r[i],controls[0][i],controls[1][i],controls[2][i],controls[3][i],controls[4][i],controls[5][i]))return false;return true;}
 bool xcomp(float*l,float*r,int n,const SharedPostModulation*context){if(p_[7]==0)return true;const auto*m=context?context->matrix:nullptr;
  if(!nativeControls_){if(m&&m->count(144))return false;for(int i=0;i<n;i++)xcomp_.process(l[i],r[i]);return true;}
  const float*controls[1];if(!effectControls(144,&xcompS_,1,n,context,controls))return false;for(int i=0;i<n;i++){xcomp_.control=controls[0][i];xcomp_.process(l[i],r[i]);}return true;}
 public:
 // Native setChunk buffer clearing; measured per effect (see PRESET_FX_RESET_2026-11-15.md).
 bool clearForPreset(){if(reverb_)reverb_->clearRingsForPreset();if(chorus_)chorus_->clearRingsForPreset();delay_.clearRingsForPreset();return true;}
 bool prepare(const float*p,int count,float sr=48000,float bpm=110,const PostChainStart&start={},const PreparedMatrix*requested=nullptr){
  valid_=false;if(!p||(count!=714&&count!=725)||!std::isfinite(sr)||sr<44100||sr>192000||!std::isfinite(bpm)||bpm<=0||start.reverbFrames<0)return false;
  for(int i=0;i<count;i++)if(!std::isfinite(p[i])||p[i]<0||p[i]>1)return false;
  for(float phase:{start.phaserPhase,start.chorusPhase,start.chorusVoicePhase[0],start.chorusVoicePhase[1],start.chorusVoicePhase[2],start.chorusVoicePhase[3],start.delayPhase})if(!std::isfinite(phase)||phase<0||phase>1)return false;
  PreparedMatrix planned;if(!requested){if(!planned.compile(p,count))return false;requested=&planned;}if(!requested->valid())return false;
  for(int i=0;i<714;i++)p_[i]=p[i];bpm_=bpm;rate_=sr;
  shaperReady_=choice(p_[241])<=10&&shaper_.configure(choice(p_[241]),p_[246],p_[247],sr,flag(p_[249]),flag(p_[242]));if(active(248,706)&&!shaperReady_)return false;
  shaper_.reset();if(!shaper_.restoreQuantizerState(start.shaperCounter))return false;
  nativeControls_=start.nativeControlStartup;phaserReady_=choice(p_[250])<=8&&phaser_.configure(choice(p_[250]),sr);if(active(256,707)&&!phaserReady_)return false;phaser_.reset(start.phaserPhase);
  for(int k=0;k<6;k++){phaserS_[k].reset(0,44100,k==3?24:240);phaserS_[k].setTarget(p_[251+k]);shaperS_[k].reset(0,44100,(k>=1&&k<=3)?240:24);shaperS_[k].setTarget(p_[243+k]);}
  for(int k=0;k<8;k++){chorusS_[k].reset(0,44100,240);chorusS_[k].setTarget(k==0?Chorus::mappedDelay(p_[258]):p_[259+k]);}
  chorus_.reset();{const bool need=active(266,708)||(nativeControls_&&requested->count(129)&&!flag(p_[708]));if(need||nativeControls_){chorus_=std::make_unique<Chorus>();if(!chorus_->configure(choice(p_[259]),p_[264],p_[265],sr)||start.chorusWrite<0||start.chorusWrite>=int(sr*.1f)){if(need)return false;chorus_.reset();}}}if(chorus_){chorus_->reset(start.chorusPhase,start.chorusWrite);for(int v=0;v<4;v++)chorus_->setVoicePhase(v,start.chorusVoicePhase[v]);}
  EqualizerSettings eq;eq.active=flag(p_[11]);for(int i=0;i<3;i++){eq.frequency[i]=p_[12+3*i];eq.q[i]=p_[13+3*i];eq.gain[i]=p_[14+3*i];}eqBase_=eq;if(!eq_.configure(eq,sr))return false;eq_.reset();for(int k=0;k<9;k++)eqS_[k].reset(p_[12+k],sr);eqEdited_=false;
  xcomp_=XComp{};if(!xcomp_.prepare(sr))return false;xcomp_.control=p_[7];xcompS_.reset(0,44100,24);xcompS_.setTarget(p_[7]);if(!correction_.configure(flag(p_[711]),flag(p_[713]),sr)||!master_.configure(p_[9],flag(p_[712])))return false;volumeS_.reset(p_[9],sr);volumeEdited_=false;correction_.reset();
  constexpr int delayParameters[8]={267,268,274,277,275,276,273,278};for(int k=0;k<8;k++){delayS_[k].reset(0,44100,k==4?24:240);delayS_[k].setTarget(p_[delayParameters[k]]);}
  delayReady_=false;delay_=Delay{};{const bool need=active(278,709)||(nativeControls_&&requested->count(137)&&!flag(p_[709]));if(need||nativeControls_){if(choice(p_[269])>20||choice(p_[270])>20||start.delayWriteL<0||start.delayWriteL>=int(sr*12.f)||start.delayWriteR<0||start.delayWriteR>=int(sr*12.f)||!delay_.configure(sr)){if(need)return false;delay_=Delay{};}else delayReady_=true;}}if(delayReady_){delay_.reset(start.delayPhase,start.delayWriteL,start.delayWriteR);}
  constexpr int reverbParameters[6]={281,285,283,286,284,287};for(int k=0;k<6;k++){reverbS_[k].reset(0,44100,240);reverbS_[k].setTarget(p_[reverbParameters[k]]);}
  reverb_.reset();{const bool need=active(287,710)||(nativeControls_&&requested->count(143)&&!flag(p_[710]));const bool ok=!(choice(p_[279])>1||choice(p_[282])>20)&&!(flag(p_[280])&&sr*delayStep[choice(p_[282])]/bpm_>float(int(sr*32.f)));if(need&&!ok)return false;if((need||nativeControls_)&&ok){reverb_=std::make_unique<Reverb>(p_[285],p_[287],start.reverbFrames,p_[286],p_[283],choice(p_[279]),p_[284],nativeControls_,sr);reverb_->setPreDelay(flag(p_[280]),choice(p_[282]),bpm_,p_[281]);}}
  valid_=true;return true;
 }
 bool canBindMatrix(const PreparedMatrix&m)const{if(!valid_||!m.valid())return false;if(m.count(115)&&!flag(p_[706])&&!shaperReady_)return false;if(m.count(121)&&!flag(p_[707])&&!phaserReady_)return false;if(m.count(129)&&!flag(p_[708])&&!chorus_)return false;if(m.count(137)&&!flag(p_[709])&&!delayReady_)return false;if(m.count(143)&&!flag(p_[710])&&!reverb_)return false;return true;}
 void xcompControlState(float&value,float&target,float&cutoff,int&state)const{value=xcompS_.value();target=xcompS_.target();cutoff=xcompS_.cutoff();state=xcompS_.state();}
 int reverbWriteIndex()const{return reverb_?reverb_->preWriteIndex():0;}
 bool reverbControlState(int k,float&value,float&target,float&cutoff,int&state)const{if(k<0||k>=6)return false;value=reverbS_[k].value();target=reverbS_[k].target();cutoff=reverbS_[k].cutoff();state=reverbS_[k].state();return true;}
 float delayPhase()const{return delay_.phase();}
 int delayWriteIndex(int c)const{return delay_.writeIndex(c);}
 bool delayControlState(int k,float&value,float&target,float&cutoff,int&state)const{if(k<0||k>=8)return false;value=delayS_[k].value();target=delayS_[k].target();cutoff=delayS_[k].cutoff();state=delayS_[k].state();return true;}
 float chorusPhase()const{return chorus_?chorus_->phase():0;}
 float chorusVoicePhase(int v)const{return chorus_?chorus_->voicePhase(v):0;}
 int chorusWriteIndex()const{return chorus_?chorus_->writeIndex():0;}
 bool chorusControlState(int k,float&value,float&target,float&cutoff,int&state)const{if(k<0||k>=8)return false;value=chorusS_[k].value();target=chorusS_[k].target();cutoff=chorusS_[k].cutoff();state=chorusS_[k].state();return true;}
 int shaperCounter()const{return shaper_.quantizerCounter();}
 bool shaperControlState(int k,float&value,float&target,float&cutoff,int&state)const{if(k<0||k>=6)return false;value=shaperS_[k].value();target=shaperS_[k].target();cutoff=shaperS_[k].cutoff();state=shaperS_[k].state();return true;}
 float phaserPhase()const{return phaser_.phase();}
 bool phaserControlState(int k,float&value,float&target,float&cutoff,int&state)const{if(k<0||k>=6)return false;value=phaserS_[k].value();target=phaserS_[k].target();cutoff=phaserS_[k].cutoff();state=phaserS_[k].state();return true;}
 bool nativeControlStartup()const{return nativeControls_;}
 float baseVolume()const{return p_[parameter::volume];}
 // Live master volume (public 9): Native smooths it with the shared 0x2ddee0 one-pole; until the first edit the
 // stationary configured volume path is kept unchanged.
 bool setVolume(float v){if(!valid_||!std::isfinite(v)||v<0||v>1)return false;p_[parameter::volume]=v;volumeS_.setTarget(v);volumeEdited_=true;return true;}
 bool volumeEdited()const{return volumeEdited_;}
 // Live EQ knob (public 12..20) for an active EQ: one-pole Native smoother per knob, no reconfiguration allocation.
 bool setEqualizerParameter(int id,float v){if(!valid_||id<12||id>20||!eqBase_.active||!std::isfinite(v)||v<0||v>1)return false;int k=id-12;
  p_[id]=v;float*knob=k%3==0?&eqBase_.frequency[k/3]:k%3==1?&eqBase_.q[k/3]:&eqBase_.gain[k/3];*knob=v;eqS_[k].setTarget(v);eqEdited_=true;return true;}
 // Live FX knob (Native-smoothed controls only, nativeControls_ startup): retargets the existing smoother.
 // Shaper mode/band switch in place (stateless in Native). HQ/sync/step/pingpong and other FX modes are refused.
 bool setEffectParameter(int id,float v){if(!valid_||!nativeControls_||!std::isfinite(v)||v<0||v>1)return false;
  // Wet 0<->nonzero needs the prepared node (Native: wet->0 silences at once; 0->wet ramps via the smoother).
  auto wetOk=[&](int wet){if(id!=wet||(p_[wet]>0&&v>0))return true;return wet==248?shaperReady_:wet==256?phaserReady_:wet==266?bool(chorus_):wet==278?delayReady_:wet==287?bool(reverb_):false;};
  ParameterSmoother*s=nullptr;float target=v;
  if(id==7){if(p_[7]==0||v==0)return false;s=&xcompS_;}
  else if(id>=251&&id<=256){if(!wetOk(256))return false;s=&phaserS_[id-251];}
  else if(id>=243&&id<=248){if(!wetOk(248))return false;s=&shaperS_[id-243];}
  else if(id==241){if(!shaperReady_||choice(v)>10||!shaper_.setMode(choice(v)))return false;p_[241]=v;return true;}
  else if(id==249){if(!shaperReady_||!shaper_.setHq(flag(v)))return false;p_[249]=v;return true;}
  else if(id==250){if(!phaserReady_||choice(v)>8||!phaser_.setMode(choice(v)))return false;p_[250]=v;return true;}
  else if(id==259){if(!chorus_||choice(v)>6||!chorus_->setMode(choice(v)))return false;p_[259]=v;return true;}
  else if(id>=269&&id<=272){if(!delayReady_||(id<=270&&choice(v)>20))return false;p_[id]=v;return true;}
  else if(id==280||id==282){if(!reverb_)return false;const bool sync=flag(id==280?v:p_[280]);const int step=choice(id==282?v:p_[282]);if(step>20||(sync&&rate_*delayStep[step]/bpm_>float(int(rate_*32.f))))return false;p_[id]=v;reverb_->setPreDelay(sync,step,bpm_,p_[281]);return true;}
  else if(id==279){if(!reverb_||choice(v)>1||!reverb_->setMode(choice(v)))return false;p_[279]=v;return true;}
  else if(id==242){if(!shaperReady_||!shaper_.setBand(flag(v)))return false;p_[242]=v;return true;}
  else if(id==706){if(!shaperReady_)return false;p_[706]=v;return true;}
  else if(id==707){if(!phaserReady_)return false;p_[707]=v;return true;}
  else if(id==708){if(!chorus_)return false;p_[708]=v;return true;}
  else if(id==709){if(!delayReady_)return false;p_[709]=v;return true;}
  else if(id==710){if(!reverb_)return false;p_[710]=v;return true;}
  else if(id==258){s=&chorusS_[0];target=Chorus::mappedDelay(v);}
  else if(id>=260&&id<=266){if(!wetOk(266))return false;s=&chorusS_[id-259];}
  else{constexpr int d[8]={267,268,274,277,275,276,273,278},rv[6]={281,285,283,286,284,287};
   for(int k=0;k<8&&!s;k++)if(d[k]==id){if(!wetOk(278))return false;s=&delayS_[k];}
   for(int k=0;k<6&&!s;k++)if(rv[k]==id){if(!wetOk(287))return false;s=&reverbS_[k];}}
  if(!s)return false;p_[id]=v;s->setTarget(target);return true;}
 // Preset-load output switches (no allocation): Boost 712 reconfigures the master stage; EQ power 11 toggles the EQ in place.
 bool setOutputSwitch(int id,bool on){if(!valid_)return false;
  if(id==712){if(!master_.configure(p_[9],on))return false;p_[712]=on?1.f:0.f;return true;}
  if(id==711||id==713){const bool warm=id==711?on:flag(p_[711]),soft=id==713?on:flag(p_[713]);if(!correction_.configure(warm,soft,rate_))return false;p_[id]=on?1.f:0.f;return true;}
  // EQ power on: the knob smoothers never ran while the EQ was off, so they ramp from 0 to the stored knobs (closest measured
  // model, PRESET_SWITCHES_2026-11-15.md; immediate enabling was 10x further from Native on a held chord).
  if(id==11){const bool was=eqBase_.active;eqBase_.active=on;if(!eq_.configure(eqBase_,rate_))return false;if(on&&!was){for(int k=0;k<9;k++){eqS_[k].reset(0,rate_,k%3==2?240.f:24.f);eqS_[k].setTarget(p_[12+k]);}eqEdited_=true;} /* EQ power on: knobs leave 0; level smoothers start fast (240 Hz), frequency/Q at 24 Hz (measured 2026-11-16) */p_[11]=on?1.f:0.f;return true;}
  return false;}
 // Host tempo change between blocks: delay sync reads the tempo per sample; synced reverb pre-delay is re-derived
 // (refused when the synced pre-delay would exceed its ring). No allocation.
 bool setTempo(float bpm){if(!valid_||!std::isfinite(bpm)||bpm<=0)return false;
  if(reverb_&&flag(p_[280])&&rate_*delayStep[choice(p_[282])]/bpm>float(int(rate_*32.f)))return false;
  bpm_=bpm;if(reverb_)reverb_->setPreDelay(flag(p_[280]),choice(p_[282]),bpm_,p_[281]);return true;}
 const float*smoothedVolume(int n){return volumeS_.process(n,rate_);}
 const EqualizerSettings&baseEqualizer()const{return eqBase_;}
 bool process(float*l,float*r,int n,const float*volume=nullptr,const float*const*eqControls=nullptr,const SharedPostModulation*context=nullptr){if(!valid_||!l||!r||n<1||n>256)return false;
  if(volume)for(int i=0;i<n;i++)if(!std::isfinite(volume[i])||volume[i]<0||volume[i]>1)return false;if(eqControls)for(int k=0;k<9;k++)if(eqControls[k])for(int i=0;i<n;i++)if(!std::isfinite(eqControls[k][i])||eqControls[k][i]<0||eqControls[k][i]>1)return false;master_.setVolume(p_[parameter::volume]);
  auto trace=[&](int stage){
#ifdef SPIREBRIDGE_POST_TRACE
   SPIREBRIDGE_POST_TRACE(stage,l,r,n);
#else
   (void)stage;
#endif
  };
  if(flag(p_[257])&&!phaser(l,r,n,context))return false;trace(0);
  if(!shaper(l,r,n,context))return false;trace(1);
  if(!flag(p_[257])&&!phaser(l,r,n,context))return false;trace(2);
  if(!chorus(l,r,n,context))return false;trace(3);
  const float*liveEq[9]{};if(eqEdited_&&eqBase_.active){for(int k=0;k<9;k++)liveEq[k]=eqControls&&eqControls[k]?eqControls[k]:eqS_[k].process(n,rate_);eqControls=liveEq;}
  if(!eqControls||!eqBase_.active)if(!eq_.configure(eqBase_,rate_))return false;
  if(!eqBase_.active&&eq_.passThrough()){}else /* inactive EQ: process() is a no-op */
  for(int i=0;i<n;i++){if(eqControls&&eqBase_.active){auto settings=eqBase_;for(int k=0;k<9;k++)if(eqControls[k]){float*knob=k%3==0?&settings.frequency[k/3]:k%3==1?&settings.q[k/3]:&settings.gain[k/3];*knob=eqControls[k][i];}if(!eq_.configure(settings,rate_))return false;}eq_.process(l[i],r[i]);}trace(4);
  if(!xcomp(l,r,n,context))return false;trace(5);
  if(!correction_.passThrough())for(int i=0;i<n;i++)correction_.process(l[i],r[i]);trace(6);
  if(!delay(l,r,n,context))return false;trace(7);
  if(!reverb(l,r,n,context))return false;trace(8);
  master_.processBlock(l,r,volume,n);trace(9);return true;
 }
};
}



// ---- mono_control_router.h ----




// ---- note_drift_pool.h ----

// ---- draw_pool.h ----

#include <cmath>
#include <cstdint>
namespace spirebridge {
// Native generic draw2f7740: alternating tables, sampling without replacement.
// Full-N compaction and the zero guard preserve float-rounded index==remaining.
template<int N>class DrawPool {
 static_assert(N>0&&N<=256);float values_[N+1]{};int remaining_=0;bool toggle_=false;uint32_t a_=0x67452301u,b_=0xefcdab89u;
 public:
 float draw(const float(&lower)[N],const float(&upper)[N]){
  if(!remaining_){for(int i=0;i<N;i++)values_[i]=toggle_?lower[i]:upper[i];remaining_=N;toggle_=!toggle_;}
  float fraction=std::fabs(float(int32_t(b_))*0x1p-31f);a_^=b_;b_+=a_;int index=int(float(remaining_)*fraction);float value=values_[index];
  for(int i=index;i<N-1;i++)values_[i]=values_[i+1];remaining_--;return value;
 }
 void seedRandom(uint32_t a,uint32_t b){a_=a;b_=b;}
 int remaining()const{return remaining_;}bool lowerHalfNext()const{return toggle_;}
 uint32_t randomA()const{return a_;}uint32_t randomB()const{return b_;}
 float slot(int index)const{return index>=0&&index<=N?values_[index]:0;}
};
}


namespace spirebridge {
// One shared pool for local poly and global/mono MIDI policies. Semitone offsets.
class NoteDriftPool:public DrawPool<4> {
 inline static constexpr float lower[4]={0,-.02f,.02f,-.04f};
 inline static constexpr float upper[4]={-.01f,.01f,-.03f,.03f};
 public:float draw(){return DrawPool<4>::draw(lower,upper);}
};
}



// ---- midi_block_lifecycle.h ----

namespace spirebridge {
// Native no-controller MIDI block lifecycle. Events wake two settling callbacks.
// Sleeping preserves published source buffers, including their final tiny ramps.
// Bend/controller-triggered wakeups must be supplied by the owner separately.
class MidiBlockLifecycle {
 int countdown_=2,lastSize=0;MidiControlFrame last;
 public:
 MidiBlockLifecycle(){reset();}
 void reset(){countdown_=2;lastSize=0;last=MidiControlFrame{};last.pitch=.4724f;}
 void wake(){countdown_=2;}
 bool prepare(MidiControlFrame*frames,int count,int eventCount,bool&awake){if(!frames||count<1||count>256||eventCount<0||eventCount>256)return false;
  if(lastSize!=count){for(int f=0;f<count;f++){float unipolar=frames[f].randomUnipolar;frames[f]=last;frames[f].keyFollow=last.pitch-.4724f;frames[f].randomBipolar=0;frames[f].randomUnipolar=unipolar;}lastSize=count;}
  for(int f=0;f<count;f++){frames[f].packedTrigger=0;for(auto&t:frames[f].trigger)t=0;}
  if(eventCount)wake();awake=countdown_!=0;return true;
 }
 void finish(const MidiControlVoice&voice,const MidiControlFrame*frames,int count){last=frames[count-1];if(countdown_>0&&voice.settled())--countdown_;}
 int countdown()const{return countdown_;}int lastBlockSize()const{return lastSize;}
};
}



// ---- midi_source_block.h ----



// ---- modulation_source_ids.h ----

// Raw preset source IDs; display menu positions differ.
// Source SHA256: 6a508eed43a6e52c2a89b0eed74abe61fa3c12d3b8cd028827abc88bd1f1cd2b
namespace spirebridge { namespace source {
inline constexpr int off=0;
inline constexpr int osc1=1;
inline constexpr int osc2=2;
inline constexpr int osc3=3;
inline constexpr int osc4=4;
inline constexpr int env1=5;
inline constexpr int env2=6;
inline constexpr int env3=7;
inline constexpr int env4=8;
inline constexpr int lfo1=9;
inline constexpr int lfo2=10;
inline constexpr int lfo3=11;
inline constexpr int lfo4=12;
inline constexpr int velocity=13;
inline constexpr int keyfollow=14;
inline constexpr int random_bipolar=15;
inline constexpr int pitchwheel=16;
inline constexpr int modwheel=17;
inline constexpr int aftertouch=18;
inline constexpr int footpedal=19;
inline constexpr int breath=20;
inline constexpr int expression=21;
inline constexpr int sustain=22;
inline constexpr int stepper1=23;
inline constexpr int stepper2=24;
inline constexpr int arpstep=25;
inline constexpr int mod1=26;
inline constexpr int mod2=27;
inline constexpr int mod3=28;
inline constexpr int mod4=29;
inline constexpr int random_unipolar=30;
inline constexpr int constant_10percent=31;
inline constexpr int constant_50percent=32;
}}


#include <array>
namespace spirebridge {
// Per-voice publication buffers for implemented MIDI sources only. Other source
// pointers remain the owner's responsibility; no silent substitute is generated.
class MidiSourceBlock {
 std::array<float,256>velocity{},inverse{},key{},bipolar{},unipolar{},constant10{},constant50{};int frames_=0;
 public:
 MidiSourceBlock(){inverse.fill(1);constant10.fill(.1f);constant50.fill(.5f);}
 bool begin(int frames){if(frames<1||frames>256)return false;frames_=frames;return true;}
 bool write(int frame,const MidiControlFrame&value){if(frame<0||frame>=frames_)return false;velocity[frame]=value.velocity;inverse[frame]=value.inverseVelocity;key[frame]=value.keyFollow;bipolar[frame]=value.randomBipolar;unipolar[frame]=value.randomUnipolar;return true;}
 bool bind(MatrixSources&sources,int initialFrames=0)const{int n=frames_?frames_:initialFrames;if(n<1||n>256)return false;sources.frames=n;sources.velocity=velocity.data();sources.inverseVelocity=inverse.data();sources.channel[source::velocity-1]=velocity.data();sources.channel[source::keyfollow-1]=key.data();sources.channel[source::random_bipolar-1]=bipolar.data();sources.channel[source::random_unipolar-1]=unipolar.data();sources.channel[source::constant_10percent-1]=constant10.data();sources.channel[source::constant_50percent-1]=constant50.data();return true;}
};
}



// ---- envelope_trigger.h ----

namespace spirebridge {
// Native envelope input is trigger group 2 (MidiControlFrame.trigger[1]).
// For ENV2..4, a NoteOn from Release restarts at zero after a >.25-second
// wall-clock gap since the previous Release->NoteOn. Native does not update
// that timestamp on every NoteOn. The owner supplies this gap and captures a
// timestamp only when requested below; audio sample count is not a substitute.
inline bool applyEnvelopeTrigger(Envelope&env,int trigger,bool amplitudeEnvelope,bool antiClick,float releaseRetriggerGap,bool&captureTimestamp){
 captureTimestamp=false;if(trigger<0||trigger>2||!std::isfinite(releaseRetriggerGap)||releaseRetriggerGap<0)return false;
 if(trigger==2){env.noteOff();return true;}
 if(trigger==1){bool released=env.stage()==Envelope::Release;bool fromCurrent=env.stage()!=Envelope::Idle;
  if(released&&!amplitudeEnvelope&&releaseRetriggerGap>.25f)fromCurrent=false;
  env.noteOn(fromCurrent,amplitudeEnvelope&&antiClick);captureTimestamp=released;
 }return true;
}
}



#include <array>
#include <algorithm>
namespace spirebridge {
// Scoped mono control router, modes0..3. No CC/sustain, controller-triggered source wakeups,
// drift, Scala, LFO/oscillator phase or polyphonic allocation are inferred here.
// Owner supplies native-style monotonic seconds for envelope retrigger policy.
class MonoControlRouter {
 int presetReleaseFrames_=0;int lastOnsetOffset_=0,lastOnsetVoice_=-1;
 struct Input{int frame,status,note,velocity;bool drift=false;}; /* drift: flag at event delivery (Native samples it in processEvents, not process) */std::array<Input,256>inputs{};std::array<MonoTransition,256>transitions{};int inputCount=0;bool valid=false;
 MonoNotePolicy policy;MidiControlVoice midi;MidiBlockLifecycle lifecycle;std::array<Envelope,4>envelopes;std::array<std::array<float,256>,4>envelopeBuffers{};std::array<float,4>timestamps{};std::array<MidiControlFrame,256>frames{};MidiSourceBlock midiSources;bool antiClick=true;
 struct ArpKey {int note,velocity;};
 std::array<ArpKey,152> arpKeys_{};
 int arpKeyCount_=0;
 bool arpChord_=false;
 bool arpLeadingRest_=false;
 bool arpHasSounded_=false;
 bool silentSourceWake_=false, arpSilentStep_=false;

 template<class Emit> void dispatchArpChord(const Input& input,Emit&& emit){
  auto* end=arpKeys_.data()+arpKeyCount_;
  auto* key=std::find_if(arpKeys_.data(),end,[&](const ArpKey& k){return k.note==input.note;});
  const bool wasTop=key!=end&&key+1==end;
  if(key!=end){std::move(key+1,end,key);--arpKeyCount_;}
  if(input.velocity||input.status==arpSilentStart){
   arpKeys_[arpKeyCount_++]={input.note,input.velocity};
   emit(policy.generated(input.frame,input.note,input.velocity,input.status==arpSilentStart?112:input.status));
  }else if(!wasTop&&key!=end&&input.drift)(void)(externalDrift_?externalDrift_:&ownDrift_)->draw(); /* Stage 8 (drift read
     back from Native pitch, 2/3-key chords): every chord note's expiry draws one value, also when it is not the top key. */
  else if(wasTop){
   if(!arpKeyCount_)emit(policy.generated(input.frame,input.note,0,112));
   else{
    const auto& top=arpKeys_[arpKeyCount_-1];
    if(top.velocity)emit(policy.generated(input.frame,top.note,top.velocity,6));
   }
  }
 }
 NoteDriftPool ownDrift_;NoteDriftPool*externalDrift_=nullptr;bool driftEnabled_=false;
 public:
 void prepareArpChord(bool enabled){arpChord_=enabled;arpKeyCount_=0;arpLeadingRest_=arpHasSounded_=false;}
 // Serialized boundary operation; next callback must match frames, no pending MIDI.
 bool prependNoteOff(int note){if(!valid||inputCount==256||note<0||note>127)return false;for(int i=inputCount;i>0;i--)inputs[i]=inputs[i-1];inputs[0]={0,0x80,note,0};inputCount++;return true;}
 // Drops this block's queued direct note events (live Arp On); returns dropped note-ons.
 int discardQueuedNotes(){int k=0,ons=0;for(int i=0;i<inputCount;i++){const auto&e=inputs[i];if(e.status==0x80||e.status==0x90){ons+=e.status==0x90&&e.velocity>0;continue;}inputs[k++]=e;}inputCount=k;return ons;}
 // Live Poly->Mono: the mono voice takes over the newest poly voice's envelopes (Native reuses that voice's state).
 void adoptEnvelopes(const Envelope*e4){for(int i=0;i<4;i++)envelopes[i]=e4[i];lifecycle.wake();}
 bool requestPresetRelease(int frames){if(!valid||inputCount||presetReleaseFrames_||frames<1||frames>256)return false;presetReleaseFrames_=frames;return true;}
 bool requestPresetRelease256(){return requestPresetRelease(256);}
 void wakeMidi(){lifecycle.wake();}
 void bindDriftPool(NoteDriftPool*pool){externalDrift_=pool;}void setDrift(bool enabled){driftEnabled_=enabled;}
 // sourceUses (optional, ENV1..4): 2 = always processed (previous behaviour, mono validation);
 // 1 = processed only while the voice is active (ENV1 not Idle at block start or a NoteOn in the block),
 // the buffer otherwise keeps its last values (measured, work/general/env_param_mod); 0 = never.
 int uses[4]={2,2,2,2};float rate_=48000;
 // Optional matrix modulation of ENV1-4 knobs (raw targets 50..55 + 8n): each ENV's knobs are re-evaluated
 // per block just before it is processed, from the current buffers: ENVs already processed this block
 // give the current block, later ones the previous block (measured exact, work/general/env_tv).
 const PreparedMatrix*envMatrix=nullptr;EnvelopeSettings envBase[4];
 void bindEnvelopeModulation(const PreparedMatrix*m,const EnvelopeSettings*base){envMatrix=m&&m->valid()&&base?m:nullptr;if(base)for(int e=0;e<4;e++)envBase[e]=base[e];}
 // Per-block parameter change of one envelope (e.g. matrix-modulated knobs); keeps the running state.
 bool setEnvelopeSettings(int e,const EnvelopeSettings&s){if(!valid||e<0||e>3||!envelopes[e].configure(s,rate_))return false;envBase[e]=s;return true;}
 bool modulateEnvelope(int env,int count,const MatrixSources*external){int base=50+8*env;bool any=false;for(int k=0;k<6;k++)any=any||envMatrix->count(base+k);if(!any)return true;
  MatrixSources src;if(external)src=*external;src.frames=count;if(!midiSources.bind(src))return false;for(int i=0;i<4;i++)src.channel[source::env1-1+i]=envelopeBuffers[i].data();
  EnvelopeSettings s=envBase[env];float*knob[6]={&s.attack,&s.decay,&s.sustain,&s.slopeTime,&s.slopeLevel,&s.release};
  for(int k=0;k<6;k++){int t=base+k,n=envMatrix->count(t);if(!n)continue;float out;if(!evaluateModulationScalar(*knob[k],matrix_curve_type[t],envMatrix->routes(t),n,src,out))return false;*knob[k]=out;}
  return envelopes[env].configure(s,rate_);}
 bool seedPitch(float pitch){return valid&&midi.seedPitch(pitch);}
 bool setGlideShape(int shape){return valid&&policy.setShape(shape);}
 bool setMode(int mode){return valid&&mode>=0&&mode<=3&&policy.setMode(mode);}
 bool setAntiClick(bool a){if(!valid)return false;antiClick=a;policy.setAntiClick(a);return midi.setAntiClick(rate_,a);}
 bool configure(int mode,float glideKnob,int shape,bool anti,const EnvelopeSettings*settings,float sr=48000,const int*sourceUses=nullptr){valid=false;silentSourceWake_=arpSilentStep_=false;presetReleaseFrames_=0;lastOnsetOffset_=0;lastOnsetVoice_=-1;if(sourceUses)for(int e=0;e<4;e++){if(sourceUses[e]<0||sourceUses[e]>2)return false;uses[e]=sourceUses[e];}else for(auto&u:uses)u=2;float step;if(mode<0||mode>3||!settings||!glideStep(glideKnob,sr,step)||!policy.configure(mode,step,shape,anti,sr)||!midi.configure(sr,anti,true))return false;for(int i=0;i<4;i++)if(!envelopes[i].configure(settings[i],sr))return false;rate_=sr;antiClick=anti;valid=true;return true;}
 bool silentSourceWake()const{return silentSourceWake_;}
 void reset(){silentSourceWake_=arpSilentStep_=false;presetReleaseFrames_=0;lastOnsetOffset_=0;lastOnsetVoice_=-1;arpKeyCount_=0;arpLeadingRest_=arpHasSounded_=false;sustainDown=false;deferred.fill(false);policy.reset();midi.reset();lifecycle.reset();for(auto&e:envelopes)e.reset();for(auto&b:envelopeBuffers)b.fill(0);timestamps.fill(0);inputCount=0;}
 bool seedRandom(uint32_t a,uint32_t b){return midi.seedRandom(a,b);}
 // Sustain pedal CC64 (measured, work/general/sustain): value>=64 holds NoteOffs; NoteOn of a held-off
 // key cancels its deferral; pedal release emits the deferred NoteOffs (ascending keys) at its frame.
 bool sustainDown=false;std::array<bool,128>deferred{};
 bool controller(int number,int value,int frame){if(number!=64||value<0||value>127||frame<0||frame>255)return false;bool down=value>=64;
  if(sustainDown&&!down){sustainDown=false;for(int k=0;k<128;k++)if(deferred[k]){deferred[k]=false;if(!enqueueNote(0x80,k,0,frame))return false;}}
  sustainDown=down;return true;}
 bool enqueue(int status,int note,int velocity,int frame){
  if(status==0xB0)return controller(note,velocity,frame);
  if(note>=0&&note<128){bool off=status==0x80||(status==0x90&&velocity==0);if(off&&sustainDown){if(!valid||frame<0||frame>255)return false;deferred[note]=true;return true;}if(status==0x90&&velocity>0)deferred[note]=false;}
  return enqueueNote(status,note,velocity,frame);}
 bool enqueueNote(int status,int note,int velocity,int frame){if(presetReleaseFrames_||!valid||inputCount==256||frame<0||frame>255||note<0||note>127||velocity<0||velocity>127||(status!=0x80&&status!=0x90)||(inputCount&&frame<inputs[inputCount-1].frame))return false;inputs[inputCount++]={frame,status,note,velocity,driftEnabled_};return true;}
 // Internal scheduler input. The public enqueue path retains MIDI key bounds.
 bool enqueueArp(int note,int velocity,int packed,int frame){
  if(!valid||inputCount==256||frame<0||frame>255||note< -24||note>127||
     velocity<0||velocity>127||(velocity==0?packed!=112&&packed!=arpSilentStart:packed!=6&&packed!=7)||
     (inputCount&&frame<inputs[inputCount-1].frame))return false;
  inputs[inputCount++]={frame,packed,note,velocity,driftEnabled_};
  return true;
 }
 // bend: optional per-frame normalized pitch offset (PitchWheel source * bend range / 127).
 // external: owner sources (controllers, LFO) merged with the MIDI and ENV buffers for ENV knobs.
 bool render(int count,float monotonicSeconds,const float*bend=nullptr,const MatrixSources*external=nullptr,const float*wheel=nullptr,float up=0,float down=0,float tuning=0,float nextGlide=-1,float fine=0,const MicroTuning* scale=nullptr){
  return renderWithMidiCallback(count,monotonicSeconds,bend,external,wheel,up,down,tuning,nextGlide,[](bool){return true;},fine,scale);
 }
 template<class MidiCallback>
 bool renderWithMidiCallback(int count,float monotonicSeconds,const float*bend,const MatrixSources*external,
                             const float*wheel,float up,float down,float tuning,float nextGlide,
                             MidiCallback&& afterMidi,float fine=0,const MicroTuning* scale=nullptr){if(!std::isfinite(fine)||!std::isfinite(nextGlide)||(nextGlide!=-1&&(nextGlide<0||nextGlide>1))||!std::isfinite(tuning)||!valid||(presetReleaseFrames_&&count!=presetReleaseFrames_)||count<1||count>256||!std::isfinite(monotonicSeconds)||monotonicSeconds<0||(inputCount&&inputs[inputCount-1].frame>=count))return false;
  std::array<bool,256>silentReleaseFrames{};
  silentSourceWake_=false;if(wheel&&wheel[0]!=0)lifecycle.wake();policy.beginBlock();int transitionCount=0;bool overflow=false;auto emit=[&](const MonoTransition&t){if(transitionCount==256){overflow=true;return;}if(t.velocity>0)lastOnsetOffset_=t.frame;transitions[transitionCount++]=t;};
  if(presetReleaseFrames_){presetReleaseFrames_=0;
   if(sustainDown){for(int i=0;i<policy.heldCount();i++){int key=policy.heldKey(i);if(key>=0)deferred[key]=true;}}
   else if(!policy.releaseAll(count-1,count-1-lastOnsetOffset_,emit)||overflow)return false;
  }
  for(int i=0;i<inputCount;i++){auto&e=inputs[i];
   if(e.status<0x80){
    auto generated=[&](MonoTransition event){
     /* Stage 8 (measured, Retrowave arp presets): a generated arp note-off also consumes one drift value, like a key
        released while others are held; the note-on draws its own. */
     if(e.drift&&event.velocity)event.drift=(externalDrift_?externalDrift_:&ownDrift_)->draw();
     else if(e.drift)(void)(externalDrift_?externalDrift_:&ownDrift_)->draw();
     /* Stage 8 (factory ARP 3rd Layer DP, SQ Explotek HFM; drift read back from Native pitch per note): a legato arp
        note-on (packed 6) draws its own value and then one more for the note it replaces, as a separate note-off would. */
     // Chord retains the replaced key until its timer expires; its release draws there.
     if(e.drift&&event.velocity&&e.status==6&&!arpChord_)(void)(externalDrift_?externalDrift_:&ownDrift_)->draw();
     emit(event);
    };
    if(arpChord_)dispatchArpChord(e,generated);
    else{silentReleaseFrames[e.frame]=!e.velocity&&(e.status==arpSilentStart||arpSilentStep_);
     arpSilentStep_=e.status==arpSilentStart;
     if(arpSilentStep_)silentSourceWake_=true;
     generated(policy.generated(e.frame,e.note,e.velocity,e.status==arpSilentStart?112:e.status));}
    if(overflow){valid=false;inputCount=0;return false;}
    continue;
   }
   bool on=e.status==0x90&&e.velocity>0;if(on)lastOnsetOffset_=e.frame;float drift=e.drift&&(on||policy.heldCount()>0)?(externalDrift_?externalDrift_:&ownDrift_)->draw():0;auto shifted=[&](MonoTransition t){t.drift=drift;emit(t);};bool ok=on?policy.noteOn(e.frame,e.note,e.velocity,shifted):policy.noteOff(e.frame,e.note,shifted);if(!ok||overflow){valid=false;inputCount=0;return false;}}
  inputCount=0;if(nextGlide>=0){float step;if(!glideStep(nextGlide,rate_,step)||!policy.setGlideStep(step))return false;}int event=0;midiSources.begin(count);bool active=envelopes[0].stage()!=Envelope::Idle||silentSourceWake_;for(int i=0;i<transitionCount;i++)if(transitions[i].velocity>0)active=true;float frozenEnvelope=envelopes[0].attackOriginValue();bool awake;if(!lifecycle.prepare(frames.data(),count,transitionCount,awake)){valid=false;return false;}
  for(int f=0;f<count;f++){midi.beginFrame();while(event<transitionCount&&transitions[event].frame==f){
   const auto& t=transitions[event++];
   const bool ok=t.arpTrigger?midi.applyArp(t.note,t.velocity,t.arpTrigger,t.glideStep,t.shape,t.drift):midi.apply(t);
   if(!ok){valid=false;return false;}
  }
   if(awake)frames[f]=wheel?midi.processWheel(frozenEnvelope,wheel[f],up,down,tuning,fine,scale):midi.process(frozenEnvelope,bend?bend[f]:0.f,tuning,fine,scale);midiSources.write(f,frames[f]);
  }
  if(!afterMidi(active)){valid=false;return false;}
  for(int env=0;env<4;env++){if(env>0&&(uses[env]==0||(uses[env]==1&&!active)))continue;
   if(envMatrix&&!modulateEnvelope(env,count,external)){valid=false;return false;}
   {bool quiet=true;for(int f=0;f<count&&quiet;f++)quiet=frames[f].trigger[1]==0;if(quiet){envelopes[env].processBlock(envelopeBuffers[env].data(),count);continue;}} /* trigger 0: no trigger/arp-chord effect */
   for(int f=0;f<count;f++){
    auto& frame=frames[f];
    int trigger=frame.trigger[1];
    const auto stage=envelopes[env].stage();
    // Native packed6 updates pitch but does not revive an idle ENV.
    if(stage==Envelope::Idle&&frame.packedTrigger==6)trigger=0;
    if(arpChord_){
     if(env==0&&trigger==2&&stage==Envelope::Idle)arpLeadingRest_=true;
     if(env==0&&trigger==1){
      // Only the first three-note start after a leading rest retains reader phase.
      if(arpLeadingRest_&&!arpHasSounded_&&frame.packedTrigger==21)frame.trigger[0]=0;
      arpLeadingRest_=false;
      arpHasSounded_=true;
     }
     // Silent chord starts and expiries leave an in-flight release alone.
     if(trigger==2&&stage==Envelope::Release)trigger=0;
    }
    if(trigger==2&&stage==Envelope::Release&&silentReleaseFrames[f])trigger=0;
    bool capture;
    float gap=std::max(0.f,monotonicSeconds-timestamps[env]);
    if(!applyEnvelopeTrigger(envelopes[env],trigger,env==0,antiClick,gap,capture)){valid=false;return false;}
    if(capture)timestamps[env]=monotonicSeconds;
    envelopeBuffers[env][f]=envelopes[env].process();
   }
  }
  if(awake)lifecycle.finish(midi,frames.data(),count);return true;
 }
 bool bindSources(MatrixSources&sources,int initialFrames=0)const{if(!valid||!midiSources.bind(sources,initialFrames))return false;for(int i=0;i<4;i++)sources.channel[source::env1-1+i]=envelopeBuffers[i].data();return true;}
 // Native OSC/LFO voice gate: ENV1 stage != Idle after this block (measured, work/general/voice_gate).
 bool envelopeActive(int e=0)const{return e>=0&&e<4&&envelopes[e].stage()!=Envelope::Idle;}
 bool freshAttack(int e=0)const{return e>=0&&e<4&&envelopes[e].freshAttack();}
 float attackOrigin(int e=0)const{return e>=0&&e<4?envelopes[e].attackOriginValue():0.f;}
 const MidiControlFrame&frame(int i)const{return frames[i];}const float*envelope(int i)const{return i>=0&&i<4?envelopeBuffers[i].data():nullptr;}int heldCount()const{return policy.heldCount();}bool healthy()const{return valid;}
};
}



// ---- poly_control_router.h ----

// ---- poly_note_policy.h ----

// ---- voice_allocation.h ----

#include <cmath>
namespace spirebridge {
struct VoiceAllocationState {int envelopeStage=0,note=-1;float envelopeProgress=0;};
// Spire's prepared-polyphony selector: first idle voice, otherwise stage/released
// priority and progress. The progress maximum is intentionally retained when a
// higher-priority candidate has smaller progress; resetting it changes selection.
// This helper is not the full MIDI allocator/event/voice lifecycle.
inline int selectPolyVoice(const VoiceAllocationState*voices,int count){
 if(count<0||count>16||(count&&!voices))return -1;
 for(int i=0;i<count;i++)if(voices[i].envelopeStage<0||voices[i].envelopeStage>5||voices[i].note< -1||voices[i].note>127||!std::isfinite(voices[i].envelopeProgress)||voices[i].envelopeProgress<0)return -1;
 for(int i=0;i<count;i++)if(voices[i].envelopeStage==0)return i;
 int best=-1,priority=0;float progress=0;
 for(int i=0;i<count;i++){int candidate=voices[i].envelopeStage+(voices[i].note==-1?1:0);if(candidate>priority)best=i;if(candidate<priority)continue;priority=candidate;
  if(progress>voices[i].envelopeProgress)continue;best=i;progress=voices[i].envelopeProgress;
 }
 return best;
}
}



#include <array>
#include <algorithm>
namespace spirebridge {
struct PolyTransition {int voice=-1;MonoTransition event;bool externalStart=false;float start=0,drift=0;};
// Raw prepared poly allocation and NoteOn metadata, modes4/5, drift supplied by
// owner. Envelope stage/progress are callback snapshots; selection overwrites
// only the selected allocator stage, before any actual envelope rendering.
class PolyNotePolicy {
 static constexpr int emptyKey=-25;
 std::array<bool,17> silent_{}; // voice holds a silent arp chord start (stage 8)
 std::array<int,17>keys{};int mode_=4,count_=16,shape_=0,heldCounter=0;float step_=0,lastPitch=.4724f;
 public:
 PolyNotePolicy(){keys.fill(emptyKey);}
 bool configure(int mode,int count,float step,int shape){if(mode<4||mode>5||count<1||count>16||!std::isfinite(step)||step<0||step>1||shape<0||shape>999)return false;mode_=mode;count_=count;step_=step;shape_=shape;return true;}
 // Preset load within poly: mode4/5 and polyphony; keys, held counter and last pitch continue. No allocation.
 bool setVoicing(int mode,int count){if(mode<4||mode>5||count<1||count>16)return false;mode_=mode;count_=count;return true;}
 bool setShape(int shape){if(shape<0||shape>999)return false;shape_=shape;return true;}
 bool setGlideStep(float step){if(!std::isfinite(step)||step<0||step>1)return false;step_=step;return true;}
 void reset(){keys.fill(emptyKey);silent_.fill(false);heldCounter=0;lastPitch=.4724f;}
 int key(int voice)const{return voice>=0&&voice<17&&keys[voice]!=emptyKey?keys[voice]:-1;}int nativeHeldCounter()const{return heldCounter;}float previousPitch()const{return lastPitch;}
 template<class Emit>bool releaseAll(int frame,int lastVoice,int lastFrame,Emit&&emit){
  if(frame<0)return false;
  for(int voice=0;voice<17;voice++)if(keys[voice]!=emptyKey){PolyTransition t;t.voice=voice;t.event.frame=voice==lastVoice?lastFrame:frame;t.event.note=keys[voice];for(int&trigger:t.event.trigger)trigger=2;if(t.event.frame>=0)emit(t);keys[voice]=emptyKey;}
  heldCounter=0;return true;
 }
 template<class Emit>bool noteOn(int frame,int note,int velocity,VoiceAllocationState*states,int stateCount,Emit&&emit,float drift=0,int arpTrigger=0){if(!states||stateCount<count_||frame<0||note<(arpTrigger?-24:0)||note>127||velocity<1||velocity>127||!std::isfinite(drift))return false;std::array<VoiceAllocationState,16>snapshot{};for(int i=0;i<count_;i++){snapshot[i]=states[i];snapshot[i].note=keys[i]==emptyKey?-1:std::max(0,keys[i]);}int selected=selectPolyVoice(snapshot.data(),count_);if(selected<0)return false;
  PolyTransition t;t.voice=selected;t.drift=drift;t.event.drift=drift;t.event.frame=frame;t.event.note=note;t.event.velocity=velocity;t.event.arpTrigger=arpTrigger;t.event.shape=shape_;t.event.glideStep=mode_==5&&heldCounter==0?0.f:step_;for(auto&f:t.event.trigger)f=1;t.externalStart=lastPitch> -1;if(t.externalStart)t.start=lastPitch;
  bool idle=states[selected].envelopeStage==0;if(idle)++heldCounter;states[selected].envelopeStage=1;states[selected].note=note;keys[selected]=note;silent_[selected]=false;lastPitch=(float(note)+drift)*(1.f/127.f);emit(t);return true;
 }
 // Silent arp chord start (velocity-mode-2 rest): ordinary voice selection; the voice keeps the key, counts as just used
 // for the rest of the block, and gets a release (left alone if already releasing). Stage 8, Native voice trace.
 // It also publishes the generated note+drift as the next voice's external glide start.
 template<class Emit>bool silentStart(int frame,int note,VoiceAllocationState*states,int stateCount,Emit&&emit,float drift=0){if(!std::isfinite(drift)||!states||stateCount<count_||frame<0||note< -24||note>127)return false;std::array<VoiceAllocationState,16>snapshot{};for(int i=0;i<count_;i++){snapshot[i]=states[i];snapshot[i].note=keys[i]==emptyKey?-1:std::max(0,keys[i]);}int selected=selectPolyVoice(snapshot.data(),count_);if(selected<0)return false;
  PolyTransition t;t.voice=selected;t.event.frame=frame;t.event.note=note;t.event.velocity=0;t.event.arpTrigger=113;for(auto&f:t.event.trigger)f=2;states[selected].note=note;states[selected].envelopeStage=1;keys[selected]=note;silent_[selected]=true;lastPitch=(float(note)+drift)*(1.f/127.f);emit(t);return true;}
 template<class Emit>bool noteOff(int frame,int note,Emit&&emit,int arpTrigger=0){if(frame<0||note<(arpTrigger?-24:0)||note>127)return false;for(int voice=0;voice<17;voice++)if(keys[voice]==note){PolyTransition t;t.voice=voice;t.event.frame=frame;t.event.note=note;t.event.velocity=0;t.event.arpTrigger=silent_[voice]&&arpTrigger?113:arpTrigger;for(auto&f:t.event.trigger)f=2;emit(t);keys[voice]=emptyKey;if(heldCounter>0&&!silent_[voice])--heldCounter;silent_[voice]=false;}return true;}
};
}








#include <array>
namespace spirebridge {
// Scoped poly control router. Owner supplies envelope source-use requirements
// (0 unused,1 local,2 local+global), monotonic time and serialized MIDI input.
// Controller-triggered source wakeups, CC/sustain, oscillator phase and drift are still external.
class PolyControlRouter {
 int liveOldVoice_=-2,liveOnsetFrame_=0;float liveOldPrev_[4]{};bool sleepClean_[17]{};int zeroCount_[17][4]{};
 int presetReleaseFrames_=0;int lastOnsetOffset_=0,lastOnsetVoice_=-1,lastGlobalOffset_=0;
 int arpNote_=-25;
 struct Input{int frame,status,note,velocity;bool drift=false;}; /* drift: flag at event delivery (Native samples it in processEvents, not process) */std::array<Input,256>inputs{};int inputCount=0;bool valid=false,antiClick=true;int uses[4]={2,2,2,2};
 PolyNotePolicy poly;MonoNotePolicy globalPolicy;std::array<MidiControlVoice,17>midi;std::array<MidiBlockLifecycle,17>lifecycle;
 std::array<std::array<Envelope,4>,17>envelopes;
 std::array<std::array<MonoTransition,256>,17>transitions{};std::array<int,17>transitionCounts{};
 std::array<std::array<std::array<float,256>,4>,17>envelopeBuffers{};std::array<std::array<float,4>,17>timestamps{};
 std::array<std::array<MidiControlFrame,256>,17>frames{};std::array<MidiSourceBlock,17>midiSources;
 std::array<bool,17> silentSourceWake_{};
 NoteDriftPool ownDrift_;NoteDriftPool*externalDrift_=nullptr;bool driftEnabled_=false;
 public:
 // Serialized boundary operation; next callback must match frames, no pending MIDI.
 // Drops this block's queued direct note events (live Arp On); returns dropped note-ons.
 // Inserts a note-off right after the first queued note-on of this block (at its frame), or at frame 0 when there is none.
 bool insertNoteOffAfterFirstOn(int note){if(!valid||inputCount==256||note<0||note>127)return false;int at=0,frame=0;for(int i=0;i<inputCount;i++)if(inputs[i].status==0x90&&inputs[i].velocity>0){at=i+1;frame=inputs[i].frame;break;}for(int i=inputCount;i>at;i--)inputs[i]=inputs[i-1];inputs[at]={frame,0x80,note,0,false};inputCount++;return true;}
 // Inserts a note-off at frame 0 ahead of the block's queued events (live switches that release held keys).
 bool prependNoteOff(int note){if(!valid||inputCount==256||note<0||note>127)return false;for(int i=inputCount;i>0;i--)inputs[i]=inputs[i-1];inputs[0]={0,0x80,note,0,false};inputCount++;return true;}
 // Live Arp On, Poly: a note-on of this block that had to steal a voice (all voices held by keys) keeps its voice;
 // the other note events of the block are dropped. heldKeys = keys held before the block. Returns dropped note-ons.
 int discardQueuedNotesExceptSteals(int heldKeys,int voiceCount,bool*kept){int k=0,ons=0,held=heldKeys;for(int i=0;i<inputCount;i++){const auto&e=inputs[i];
  if(e.status==0x90&&e.velocity>0&&held>=voiceCount){inputs[k++]=e;if(kept)kept[e.note]=true;held++;continue;}
  if(e.status==0x80||e.status==0x90){ons+=e.status==0x90&&e.velocity>0;continue;}inputs[k++]=e;}inputCount=k;return ons;}
 int discardQueuedNotes(){int k=0,ons=0;for(int i=0;i<inputCount;i++){const auto&e=inputs[i];if(e.status==0x80||e.status==0x90){ons+=e.status==0x90&&e.velocity>0;continue;}inputs[k++]=e;}inputCount=k;return ons;}
 // Live Poly->Mono: Native's internal preset release of the old router, computed after this block's MIDI (offsets from the
 // last onset before the block; with a note-on inside the block all keys release at its last frame).
 bool liveRelease_=false;bool requestLiveRelease(){if(!valid||presetReleaseFrames_)return false;liveRelease_=true;return true;}
 /* After a live Poly->Mono block with a note-on inside it: the previous newest voice's envelope level just before that note-on
    (0 when there was none or it was released); -1 without a note-on in the block (release-from-attack rule), -2 when the
    note-on reused that voice (nothing to redo). Valid until the next live release. */
 float liveAttackOrigin(int e)const{if(liveOldVoice_==-2||e<0||e>3)return -1.f;if(liveOldVoice_==-3)return -2.f; /* same voice retriggered: already from its own level */if(liveOldVoice_<0||liveOldVoice_>15)return 0.f;
  return liveOnsetFrame_>0?envelopeBuffers[liveOldVoice_][e][liveOnsetFrame_-1]:liveOldPrev_[e];}
 int lastOnsetVoice()const{return lastOnsetVoice_;}const Envelope&envelopeAt(int v,int e)const{return envelopes[v][e];}const MidiControlVoice&midiAt(int v)const{return midi[v];}
 void silenceVoice(int v){if(v>=0&&v<17)for(auto&e:envelopes[v])e.reset();}
 bool requestPresetRelease(int frames){if(!valid||inputCount||presetReleaseFrames_||frames<1||frames>256)return false;presetReleaseFrames_=frames;return true;}
 bool requestPresetRelease256(){return requestPresetRelease(256);}
 float previousPitch()const{return poly.previousPitch();}
 bool setGlideShape(int shape){return valid&&poly.setShape(shape)&&globalPolicy.setShape(shape);}
 bool setVoicing(int mode,int count){if(!valid||!poly.setVoicing(mode,count)||!globalPolicy.setMode(mode))return false;return true;}
 void wakeMidi(){for(auto&v:lifecycle)v.wake();}
 void bindDriftPool(NoteDriftPool*pool){externalDrift_=pool;}void setDrift(bool enabled){driftEnabled_=enabled;}
 bool setAntiClick(bool a){if(!valid)return false;antiClick=a;for(auto&m:midi)if(!m.setAntiClick(rate_,a))return false;return true;}
 bool configure(int mode,int voiceCount,float glideKnob,int shape,bool anti,const EnvelopeSettings*settings,const int*sourceUses,float sr=48000){valid=false;silentSourceWake_.fill(false);for(auto&z:zeroCount_)for(int&c:z)c=0;for(bool&c:sleepClean_)c=false;liveOldVoice_=-2;presetReleaseFrames_=0;lastOnsetOffset_=0;lastOnsetVoice_=-1;lastGlobalOffset_=0;float step;if(!settings||!sourceUses||!glideStep(glideKnob,sr,step)||!poly.configure(mode,voiceCount,step,shape)||!globalPolicy.configure(mode,step,shape,anti,sr))return false;
  for(int e=0;e<4;e++){if(sourceUses[e]<0||sourceUses[e]>2)return false;uses[e]=sourceUses[e];}
  for(int voice=0;voice<17;voice++){if(!midi[voice].configure(sr,anti,voice==16))return false;for(int e=0;e<4;e++)if(!envelopes[voice][e].configure(settings[e],sr))return false;}rate_=sr;antiClick=anti;valid=true;return true;
 }
 void reset(){silentSourceWake_.fill(false);for(auto&z:zeroCount_)for(int&c:z)c=0;for(bool&c:sleepClean_)c=false;liveOldVoice_=-2;presetReleaseFrames_=0;lastOnsetOffset_=0;lastOnsetVoice_=-1;lastGlobalOffset_=0;arpNote_=-25;sustainDown=false;deferred.fill(false);poly.reset();globalPolicy.reset();inputCount=0;for(auto&v:midi)v.reset();for(auto&v:lifecycle)v.reset();for(auto&v:envelopes)for(auto&e:v)e.reset();for(auto&v:envelopeBuffers)for(auto&e:v)e.fill(0);for(auto&v:timestamps)v.fill(0);}
 bool seedRandom(int voice,uint32_t a,uint32_t b){return voice>=0&&voice<17&&midi[voice].seedRandom(a,b);}
 // Sustain pedal CC64 (measured, work/general/sustain): value>=64 holds NoteOffs; NoteOn of a held-off
 // key cancels its deferral; pedal release emits the deferred NoteOffs (ascending keys) at its frame.
 bool sustainDown=false;std::array<bool,128>deferred{};
 bool controller(int number,int value,int frame){if(number!=64||value<0||value>127||frame<0||frame>255)return false;bool down=value>=64;
  if(sustainDown&&!down){sustainDown=false;for(int k=0;k<128;k++)if(deferred[k]){deferred[k]=false;if(!enqueueNote(0x80,k,0,frame))return false;}}
  sustainDown=down;return true;}
 bool enqueue(int status,int note,int velocity,int frame){
  if(status==0xB0)return controller(note,velocity,frame);
  if(note>=0&&note<128){bool off=status==0x80||(status==0x90&&velocity==0);if(off&&sustainDown){if(!valid||frame<0||frame>255)return false;deferred[note]=true;return true;}if(status==0x90&&velocity>0)deferred[note]=false;}
  return enqueueNote(status,note,velocity,frame);}
 bool enqueueNote(int status,int note,int velocity,int frame){if(presetReleaseFrames_||!valid||inputCount==256||frame<0||frame>255||note<0||note>127||velocity<0||velocity>127||(status!=0x80&&status!=0x90)||(inputCount&&frame<inputs[inputCount-1].frame))return false;inputs[inputCount++]={frame,status,note,velocity,driftEnabled_};return true;}
 bool enqueueArp(int note,int velocity,int packed,int frame){
  if(!valid||inputCount==256||frame<0||frame>255||note< -24||note>127||
     velocity<0||velocity>127||(velocity==0?packed!=112&&packed!=113:packed!=7)||
     (inputCount&&frame<inputs[inputCount-1].frame))return false;
  inputs[inputCount++]={frame,packed,note,velocity,driftEnabled_};return true;
 }
 // bend: optional per-frame normalized pitch offset shared by all voices (wheel * range / 127).
 // Optional matrix modulation of ENV knobs per voice (same measured ordering as MonoControlRouter):
 // per block and voice, ENV n knobs are re-evaluated just before ENV n is processed. external[voice]
 // supplies owner sources for that voice (controllers, its previous-block LFO buffers) or nullptr.
 const PreparedMatrix*envMatrix=nullptr;EnvelopeSettings envBase[4];float rate_=48000;
 void bindEnvelopeModulation(const PreparedMatrix*m,const EnvelopeSettings*base){envMatrix=m&&m->valid()&&base?m:nullptr;if(base)for(int e=0;e<4;e++)envBase[e]=base[e];}
 bool modulateEnvelope(int voice,int env,int count,const MatrixSources*external){int base=50+8*env;bool any=false;for(int k=0;k<6;k++)any=any||envMatrix->count(base+k);if(!any)return true;
  MatrixSources src;if(external)src=*external;src.frames=count;if(!midiSources[voice].bind(src))return false;for(int i=0;i<4;i++)src.channel[source::env1-1+i]=envelopeBuffers[voice][i].data();
  EnvelopeSettings s=envBase[env];float*knob[6]={&s.attack,&s.decay,&s.sustain,&s.slopeTime,&s.slopeLevel,&s.release};
  for(int k=0;k<6;k++){int t=base+k,n=envMatrix->count(t);if(!n)continue;float out;if(!evaluateModulationScalar(*knob[k],matrix_curve_type[t],envMatrix->routes(t),n,src,out))return false;*knob[k]=out;}
  return envelopes[voice][env].configure(s,rate_);}
 bool render(int count,float monotonicSeconds,const float*bend=nullptr,const MatrixSources*const*ownerSources=nullptr,const float*wheel=nullptr,float up=0,float down=0,float tuning=0,float nextGlide=-1,float fine=0,const MicroTuning* scale=nullptr){
  return renderWithMidiCallback(count,monotonicSeconds,bend,ownerSources,wheel,up,down,tuning,nextGlide,
                                [](const bool*){return true;},fine,scale);
 }
 template<class MidiCallback>
 bool renderWithMidiCallback(int count,float monotonicSeconds,const float*bend,const MatrixSources*const*ownerSources,
                             const float*wheel,float up,float down,float tuning,float nextGlide,
                             MidiCallback&& afterMidi,float fine=0,const MicroTuning* scale=nullptr){if(!std::isfinite(fine)||!std::isfinite(nextGlide)||(nextGlide!=-1&&(nextGlide<0||nextGlide>1))||!std::isfinite(tuning)||!valid||(presetReleaseFrames_&&count!=presetReleaseFrames_)||count<1||count>256||!std::isfinite(monotonicSeconds)||monotonicSeconds<0||(inputCount&&inputs[inputCount-1].frame>=count))return false;
  std::array<VoiceAllocationState,16>states{};for(int i=0;i<16;i++){states[i].envelopeStage=envelopes[i][0].stage();states[i].envelopeProgress=envelopes[i][0].progressValue();}
  transitionCounts.fill(0);std::array<bool,17>external{};std::array<float,17>starts{};bool overflow=false;
  auto append=[&](int voice,const MonoTransition&t){int&n=transitionCounts[voice];if(n==256){overflow=true;return;}transitions[voice][n++]=t;};
  auto local=[&](const PolyTransition&t){if(t.event.velocity>0){lastOnsetVoice_=t.voice;lastOnsetOffset_=t.event.frame;}append(t.voice,t.event);if(t.externalStart){external[t.voice]=true;starts[t.voice]=t.start;}};auto global=[&](const MonoTransition&t){lastGlobalOffset_=t.frame;append(16,t); };globalPolicy.beginBlock();
  const int snapVoice=lastOnsetVoice_,snapOffset=lastOnsetOffset_,snapGlobal=lastGlobalOffset_;
  if(presetReleaseFrames_){presetReleaseFrames_=0;
   if(sustainDown){for(int v=0;v<17;v++){int key=poly.key(v);if(key>=0)deferred[key]=true;}}
   else if(!poly.releaseAll(count-1,lastOnsetVoice_,count-1-lastOnsetOffset_,local)||!globalPolicy.releaseAll(count-1,count-1-lastGlobalOffset_,global)||overflow)return false;
  }

  silentSourceWake_.fill(false);
  for(int i=0;i<inputCount;i++){auto&e=inputs[i];
   if(e.status<0x80){
    auto* pool=externalDrift_?externalDrift_:&ownDrift_;
    /* Stage 8 (drift read back from Native pitch, poly Chord velocity mode 2 rests): a silent chord start sounds nothing
       but draws like a note-on (voice + global lane, two values); its expiry is an ordinary generated note-off (one). */
    if(!e.velocity&&e.status==113){float silentDrift=e.drift?pool->draw():0;if(e.drift)(void)pool->draw();
     /* ... and takes a voice by the ordinary allocation (a sounding one is released, a releasing one keeps its release),
        keeping the key; Native voice trace, factory SQ Only One / SQ Preview V. */
     auto silent=[&](const PolyTransition&t){silentSourceWake_[t.voice]=true;local(t);};
     if(!poly.silentStart(e.frame,e.note,states.data(),16,silent,silentDrift)||overflow){inputCount=0;valid=false;return false;}continue;}
    float drift=e.drift&&e.velocity?pool->draw():0;
    bool ok=e.velocity?poly.noteOn(e.frame,e.note,e.velocity,states.data(),16,local,drift,e.status):
      poly.noteOff(e.frame,e.note,local,e.status);
    if(!ok||overflow){inputCount=0;valid=false;return false;}
    if(e.drift&&!e.velocity)(void)pool->draw(); /* Stage 8 (measured): a generated arp note-off consumes one drift value */
    if(!e.velocity&&arpNote_!=e.note)continue;
    arpNote_=e.velocity?e.note:-25;
    auto event=globalPolicy.generated(e.frame,e.note,e.velocity,e.status);
    if(e.drift&&e.velocity)event.drift=pool->draw();
    global(event);
    if(overflow){inputCount=0;valid=false;return false;}
    continue;
   }
   bool on=e.status==0x90&&e.velocity>0;float localDrift=e.drift&&on?(externalDrift_?externalDrift_:&ownDrift_)->draw():0;bool a=on?poly.noteOn(e.frame,e.note,e.velocity,states.data(),16,local,localDrift):poly.noteOff(e.frame,e.note,local);float globalDrift=e.drift&&(on||globalPolicy.heldCount()>0)?(externalDrift_?externalDrift_:&ownDrift_)->draw():0;auto shiftedGlobal=[&](MonoTransition t){t.drift=globalDrift;global(t);};bool b=on?globalPolicy.noteOn(e.frame,e.note,e.velocity,shiftedGlobal):globalPolicy.noteOff(e.frame,e.note,shiftedGlobal);if(!a||!b||overflow){inputCount=0;valid=false;return false;}}
  if(liveRelease_){liveRelease_=false;const bool inBlock=lastOnsetVoice_!=snapVoice||lastOnsetOffset_!=snapOffset;
   liveOldVoice_=inBlock?-3:-2;if(inBlock&&snapVoice!=lastOnsetVoice_){/* a released (or idle) previous voice gives level 0 (measured) */liveOldVoice_=snapVoice>=0&&snapVoice<16&&envelopes[snapVoice][0].stage()!=Envelope::Release&&envelopes[snapVoice][0].stage()!=Envelope::Idle?snapVoice:-1;liveOnsetFrame_=lastOnsetOffset_;for(int e=0;e<4;e++)liveOldPrev_[e]=snapVoice>=0&&snapVoice<16?envelopes[snapVoice][e].value():0.f;}
   if(sustainDown){for(int v=0;v<17;v++){int key=poly.key(v);if(key>=0)deferred[key]=true;}}
   else if(!poly.releaseAll(count-1,inBlock?-1:snapVoice,inBlock?count-1:count-1-snapOffset,local)||!globalPolicy.releaseAll(count-1,count-1-snapGlobal,global)||overflow)return false;}
  inputCount=0;if(nextGlide>=0){float step;if(!glideStep(nextGlide,rate_,step)||!poly.setGlideStep(step)||!globalPolicy.setGlideStep(step))return false;}
  // Publish every MIDI lane before any envelope reads the current Stepper block.
  bool activeVoices[17]{};
  for(int voice=0;voice<17;voice++){
   if(external[voice]&&!midi[voice].setExternalStart(starts[voice])){valid=false;return false;}
   bool& active=activeVoices[voice];active=envelopes[voice][0].stage()!=Envelope::Idle||silentSourceWake_[voice];for(int i=0;i<transitionCounts[voice];i++)if(transitions[voice][i].velocity>0)active=true;
   /* Clean sleep: the previous block of the same size ran asleep without events, so its frames (triggers cleared) and the
      MIDI source buffers already hold exactly what this block would write again. */
   if(sleepClean_[voice]&&!external[voice]&&transitionCounts[voice]==0&&lifecycle[voice].countdown()==0&&lifecycle[voice].lastBlockSize()==count&&!(wheel&&wheel[0]!=0)){
    midi[voice].beginFrame();midiSources[voice].begin(count);continue;}
   sleepClean_[voice]=false;
   if(wheel&&wheel[0]!=0)lifecycle[voice].wake();bool awake;if(!lifecycle[voice].prepare(frames[voice].data(),count,transitionCounts[voice],awake)){valid=false;return false;}float origin=envelopes[voice][0].attackOriginValue();midiSources[voice].begin(count);int event=0;
   for(int f=0;f<count;f++){midi[voice].beginFrame();while(event<transitionCounts[voice]&&transitions[voice][event].frame==f){
    const auto& t=transitions[voice][event++];
    bool ok=t.arpTrigger?midi[voice].applyArp(t.note,t.velocity,t.arpTrigger,t.glideStep,t.shape,t.drift):midi[voice].apply(t);
    if(!ok){valid=false;return false;}
   }if(awake)frames[voice][f]=wheel?midi[voice].processWheel(origin,wheel[f],up,down,tuning,fine,scale):midi[voice].process(origin,bend?bend[f]:0.f,tuning,fine,scale);midiSources[voice].write(f,frames[voice][f]);
   }
   if(awake)lifecycle[voice].finish(midi[voice],frames[voice].data(),count);
   sleepClean_[voice]=!awake&&transitionCounts[voice]==0&&!external[voice];
  }
  if(!afterMidi(activeVoices)){valid=false;return false;}
  for(int voice=0;voice<17;voice++){
   const bool active=activeVoices[voice];
   /* Frame triggers come only from this block's transitions (beginFrame/prepare clear them): no transition, no trigger. */
   bool voiceQuiet=true;if(transitionCounts[voice])for(int f=0;f<count;f++)voiceQuiet&=frames[voice][f].trigger[1]==0;
   for(int e=0;e<4;e++){bool render=e==0||(voice==16?uses[e]==2:uses[e]>0&&active);if(!render)continue;
    if(envMatrix&&!modulateEnvelope(voice,e,count,ownerSources?ownerSources[voice]:nullptr)){valid=false;return false;}
    // Idle envelope without triggers in this block: process() only yields 0 (no state change) - same values, no per-sample work.
    if(voiceQuiet){if(envelopes[voice][e].stage()==Envelope::Idle){envelopes[voice][e].process();
       if(zeroCount_[voice][e]<count){std::fill_n(envelopeBuffers[voice][e].data(),count,0.f);zeroCount_[voice][e]=count;}} /* already zero: same contents */
      else{envelopes[voice][e].processBlock(envelopeBuffers[voice][e].data(),count);zeroCount_[voice][e]=0;} /* trigger 0: applyEnvelopeTrigger is a no-op */
      continue;}
    zeroCount_[voice][e]=0;
    for(int f=0;f<count;f++){bool capture;float gap=std::max(0.f,monotonicSeconds-timestamps[voice][e]);int tr=frames[voice][f].trigger[1];if(tr==2&&frames[voice][f].packedTrigger==0x71&&envelopes[voice][e].stage()==Envelope::Release)tr=0; /* silent chord start/expiry leaves an in-flight release alone */
     if(!applyEnvelopeTrigger(envelopes[voice][e],tr,e==0,antiClick,gap,capture)){valid=false;return false;}if(capture)timestamps[voice][e]=monotonicSeconds;envelopeBuffers[voice][e][f]=envelopes[voice][e].process();}
   }
  }return true;
 }
 bool bindSources(int voice,MatrixSources&sources,int initialFrames=0)const{if(!valid||voice<0||voice>16||!midiSources[voice].bind(sources,initialFrames))return false;for(int e=0;e<4;e++)sources.channel[source::env1-1+e]=envelopeBuffers[voice][e].data();return true;}
 // Native OSC/LFO voice gate: ENV1 stage != Idle after this block (measured, work/general/voice_gate).
 // Live ADSR knob edit: retains each envelope stage/value/progress (Envelope::configure keeps state).
 bool setEnvelopeSettings(int e,const EnvelopeSettings&s){if(!valid||e<0||e>3)return false;for(int v=0;v<17;v++)if(!envelopes[v][e].configure(s,rate_))return false;envBase[e]=s;return true;}
 bool envelopeActive(int voice,int e=0)const{return voice>=0&&voice<17&&e>=0&&e<4&&envelopes[voice][e].stage()!=Envelope::Idle;}
 bool silentSourceWake(int voice)const{return voice>=0&&voice<17&&silentSourceWake_[voice];}
 VoiceAllocationState allocationState(int voice)const{return voice>=0&&voice<16?VoiceAllocationState{int(envelopes[voice][0].stage()),poly.key(voice),envelopes[voice][0].progressValue()}:VoiceAllocationState{};}
 bool freshAttack(int voice,int e=0)const{return voice>=0&&voice<17&&e>=0&&e<4&&envelopes[voice][e].freshAttack();}
 float attackOrigin(int voice,int e=0)const{return voice>=0&&voice<17&&e>=0&&e<4?envelopes[voice][e].attackOriginValue():0.f;}
 const MidiControlFrame&frame(int voice,int i)const{return frames[voice][i];}const float*envelope(int voice,int e)const{return voice>=0&&voice<17&&e>=0&&e<4?envelopeBuffers[voice][e].data():nullptr;}int key(int voice)const{return poly.key(voice);}bool healthy()const{return valid;}
};
}



// ---- matrix_refresh.h ----

namespace spirebridge {
// Native deferred matrix rebuild (Spire 1.5.10): parameter setter 0x35f670 arms a countdown of 10
// if it is idle; the audio callback 0x32c8f0 decrements it at its start and rebuilds all routes when
// it reaches 0. A route change therefore applies from the 10th callback after the first change,
// independent of block size; further changes inside the window apply together, without re-arming.
// Arming parameters measured (work/general/route_refresh/arm.jsonl): matrix slots 288..437 and
// ENV1-4 / LFO1-4 inline target/amount/velocity (123..128 + 16*k, k=0..7). Chunk load rebuilds
// immediately (0x1f4c20 -> 0x360ff0); that path is not re-measured here.
inline bool isMatrixRouteParameter(int id){
 if(id>=288&&id<=437)return true;
 if(id<123||id>240)return false;int offset=(id-123)%16;return offset<6;}
class MatrixRefreshSchedule {
 int countdown_=0;
 public:
 void parameterChanged(int id){if(isMatrixRouteParameter(id)&&countdown_==0)countdown_=10;}
 // Call once at the start of every audio callback, before MIDI events; true -> recompile now.
 bool beginCallback(){if(countdown_==0)return false;return --countdown_==0;}
 void loaded(){countdown_=0;} // caller compiles synchronously after loading a chunk
 int pending()const{return countdown_;}
};
}



// ---- lfo.h ----

#include <cmath>
#include <cstdint>


// ---- lfo_phase_pool.h ----

namespace spirebridge {
// Shared by all17 voices of one LFO node; uniform16-point phase grid.
class LfoPhasePool:public DrawPool<8> {
 inline static constexpr float lower[8]={0,.0625f,.125f,.1875f,.25f,.3125f,.375f,.4375f};
 inline static constexpr float upper[8]={.5f,.5625f,.625f,.6875f,.75f,.8125f,.875f,.9375f};
 public:float draw(){return DrawPool<8>::draw(lower,upper);}
};
}


#include <algorithm>
namespace spirebridge {
struct LfoSettings {float rate=.5f,morph=.5f,symmetry=.5f,amplitude=.5f,phase=.5f,fadeIn=0,bpm=110;int form=0,timeDivision=1;bool sync=false,global=false,drift=false;};
// LFO forms0..51: analytic Sin/Tri/Pulse, deterministic S&H/S&G, generated factory bank0.
// Factory models are borrowed/prepared offRT. Free-phase clock/restart policy is external.
class Lfo {
 LfoSettings s{};double phase_=0,step=0;float fade=0,fadeStep=1;bool fading=false,configured=false;uint32_t randomA_=0x67452301u,randomB_=0xefcdab89u;float held_=0,randomDelta_=0;float lastNoteClock_=0,rateDrift_=0;bool randomPending_=false;const HarmonicWave*factory_[3]{};
 inline static constexpr float rateCurve[12]={0,.06f,.17f,.33f,.83f,1.25f,2,2.9f,5,10,30,100};
 inline static constexpr float divisions[21]={3840,1920,960,480,240,180,160,120,90,80,60,45,40,30,22.5f,20,15,11.25f,10,7.5f,3.75f};
 inline static constexpr float fadeTime[32]={0,.0275f,.0555f,.0868f,.1196f,.1557f,.1954f,.2374f,.2865f,.3394f,.3973f,.4653f,.5407f,.6254f,.7213f,.8332f,.9628f,1.1131f,1.2887f,1.4954f,1.7437f,2.046f,2.4115f,2.8684f,3.4409f,4.1841f,5.171f,6.4866f,8.2486f,10.5059f,13.1646f,16};
 inline static constexpr float fadeCurve[32]={0,.0155f,.032f,.0494f,.0677f,.087f,.1071f,.1282f,.1502f,.1731f,.1969f,.2216f,.2474f,.2742f,.3019f,.3306f,.3604f,.3912f,.4232f,.4565f,.4909f,.5267f,.564f,.6028f,.6432f,.6857f,.7301f,.7771f,.8269f,.8799f,.9372f,1};
 static float curve(const float*t,float p,int n){float x=p*(n-1);int i=std::min(n-2,int(x));return t[i]+(t[i+1]-t[i])*(x-i);}
 public:
 void bindFactoryWaves(const HarmonicWave*previous,const HarmonicWave*center,const HarmonicWave*next){factory_[0]=previous;factory_[1]=center;factory_[2]=next;}
 bool configure(const LfoSettings&v,float sampleRate=48000){configured=false;for(float p:{v.rate,v.morph,v.symmetry,v.amplitude,v.phase,v.fadeIn})if(!std::isfinite(p)||p<0||p>1)return false;if(v.form<0||v.form>51||v.timeDivision<0||v.timeDivision>20||!std::isfinite(sampleRate)||sampleRate<=0||!std::isfinite(v.bpm)||v.bpm<=0)return false;if(v.form>=5){int wave=v.form-3;if(!factory_[0]||!factory_[1]||!factory_[2]||factory_[0]->wave()!=(wave==2?48:wave-1)||factory_[1]->wave()!=wave||factory_[2]->wave()!=(wave==48?2:wave+1))return false;}s=v;float hz;if(s.sync)hz=s.bpm/divisions[s.timeDivision];else{float x=(s.rate+rateDrift_)*11.f;int index=int(x),next=index<11?index+1:0;hz=rateCurve[index]+(rateCurve[next]-rateCurve[index])*(x-float(index));}step=double(hz/sampleRate);float time=curve(fadeTime,s.fadeIn,32);fading=time!=0;fadeStep=1.f/(time*sampleRate+1.f);configured=true;return true;}
 static float fixedPhase(float p){if(p<.03f)return 0;if(p<.06f)return .25f;float x=std::min(.95f,p*1.137f-.068219997f);float y=x+.243894994f;return y>1?x-.756105006f:y;}
 void beginBlock(bool retrigger){if(retrigger)fade=0;}
 void noteOn(bool resetFade=true){if(!configured)return;if(resetFade)fade=0;if(s.phase>=.03f){phase_=double(fixedPhase(s.phase));rateDrift_=0;}}
 void setPhase(double cycles){phase_=std::isfinite(cycles)?cycles-std::floor(cycles):0;}
 double phase()const{return phase_;}
 // Per-sample matrix-modulated morph / symmetry (native vector-clamped routes in 0x359b10).
 void setMorphSymmetry(float morph,float symmetry){if(std::isfinite(morph)&&morph>=0&&morph<=1)s.morph=morph;if(std::isfinite(symmetry)&&symmetry>=0&&symmetry<=1)s.symmetry=symmetry;}
 // Matrix-modulated NoteOn (kernel 0x359b10 at trigger): start = clamp(fixedPhase(knob)+routes of the trigger
 // block, 0..1). This clock-free diagnostic entry keeps start0 running;
 // VoiceEngine uses noteOnOwned for native fresh/long-gap restart policy.
 void noteOnAt(double start,bool resetFade=true){if(!configured)return;if(resetFade)fade=0;if(start!=0){phase_=start;rateDrift_=0;}}
 // Owner supplies the callback clock and native callback-final ENV1 fresh flag.
 // The native clock is read twice; its gap only selects a >1second restart.
 bool noteOnOwned(double start,bool fresh,float now,LfoPhasePool&pool,bool resetFade=true){
  if(!configured||!std::isfinite(start)||start<0||start>1||!std::isfinite(now)||now<0)return false;
  if(resetFade)fade=0;if(start!=0){phase_=start;rateDrift_=0;}
  else{float elapsed=now-lastNoteClock_;lastNoteClock_=now;if(fresh&&elapsed>1.f)phase_=double(pool.draw());if(s.drift)rateDrift_=pool.draw()*.01f;}
  return true;
 }
 // Native Triangle evaluates 0/0 at this point; audio stays finite, provenance is separate.
 bool exceptionalNextOutput()const{return configured&&s.form==1&&s.morph==0&&phase_==0;}
 float process(){
  if(!configured)return 0;float raw;
  if(s.form==0){float sine=float(std::sin(phase_*6.283185482025146484375-1.570796370506286621094)*.5+.5);
   if(s.morph<=.5f){float triangle=float(phase_>.5?2-2*phase_:2*phase_);raw=triangle+(sine-triangle)*2*s.morph;}
   else{float x=s.morph*2-1,gain=(x*x*10)*x+1;raw=std::clamp((sine-.5f)*gain,-.5f,.5f)+.5f;}
  }else if(s.form==1){double m=s.morph;if(m==0)raw=float(1-phase_);else if(m==1)raw=float(phase_);else raw=float(phase_>m?(1-phase_)/double(1.f-s.morph):phase_/m);}
  else if(s.form==2){double threshold=double(s.morph)*double(.98f);threshold+=double(.01f);raw=phase_>threshold?0.f:1.f;}
  else if(s.form==3||s.form==4){if(randomPending_){randomPending_=false;if(s.form==4)held_+=randomDelta_;float value=float(int32_t(randomB_))*0x1p-32f;randomA_^=randomB_;randomB_+=randomA_;if(s.form==3)held_=value+.5f;else{randomDelta_=.5f-held_;randomDelta_+=value;}}
   raw=s.form==3?held_:float(double(randomDelta_)*phase_+double(held_));}
  else{float phase=float(phase_*4096.0);int first=s.morph<=.5f?0:1;float factor=s.morph;if(first)factor+=-.5f;factor+=factor;
   auto sample=[&](int index){return phase==4096.f?factory_[index]->sampleRaw(0,1):factory_[index]->sampleRaw(phase,0);};
   float a=sample(first),b=sample(first+1);float value=(b-a)*factor;value+=a;raw=value*.5f;raw+=.5f;}
  phase_+=step;if(phase_>=1){phase_-=std::floor(phase_);if(s.form==3||s.form==4)randomPending_=true;}float out=((raw-1)+s.symmetry)*s.amplitude;
  if(fading&&fade!=1){fade=std::min(1.f,fade+fadeStep);out*=curve(fadeCurve,fade,32);}return out;
 }
};
}



// ---- lfo_parameter_binding.h ----


namespace spirebridge {
struct LfoControlMapping {
 LfoSettings settings[4];bool enabled[4]{};int rejectedParameter=-1;const char*reason="not decoded";
};
// Scoped import: only used LFOs are decoded. Unsupported lifecycle modes are
// explicit refusals; unrelated dormant preset settings do not activate a source.
inline bool decodeLfoControls(const float*p,int count,LfoControlMapping&out,float bpm=110,bool unrouted=true){
 LfoControlMapping result;PreparedMatrix matrix;
 auto fail=[&](int id,const char*reason){out=LfoControlMapping{};out.rejectedParameter=id;out.reason=reason;return false;};
 if(!std::isfinite(bpm)||bpm<=0)return fail(-1,"invalid LFO host tempo");
 if(!matrix.compile(p,count))return fail(matrix.rejectedParameter(),matrix.reason());
 auto choice=[](float v){return int(v*999.98999f);};
 // Unrouted LFOs are prepared too (live routing); the engine does not run an LFO no route reads.
 for(int i=0;i<4;i++)if(unrouted||matrix.sourceUsage(8+i)){
  int b=parameter::lfo1_rate+16*i;




  auto&s=result.settings[i];s.drift=int(p[parameter::drift]*1.99f)!=0;s.sync=int(p[b+3]*1.99f)!=0;s.bpm=bpm;s.global=int(p[b+4]*1.99f)!=0;s.rate=p[b];s.timeDivision=choice(p[b+1]);s.symmetry=p[b+2];s.morph=p[b+5];s.phase=p[b+6];s.form=std::min(51,choice(p[b+7]));s.amplitude=p[b+8];s.fadeIn=p[b+9];
  if(s.timeDivision>20){if(!matrix.sourceUsage(8+i)){s={};continue;}return fail(b+1,"LFO division outside measured range");}
  result.enabled[i]=true;
 }
 result.reason="local/global LFO forms0..51 controls mapped; free phase requires declared clock context; whole-preset support unassessed";out=result;return true;
}
}



// ---- controller_source_block.h ----

// ---- controller_smoother.h ----

#include <cmath>
#include <algorithm>
namespace spirebridge {
// Awake controller kernel. Event normalization/queueing, first-event policy,
// block sleeping and source publication are responsibilities of the owner.
class ControllerSmoother {
 float current_=0,target_=0,coefficient_=0,sr=48000;int elapsed=0;bool first=false,pitch=false;
 public:
 bool configure(float rate,bool pitchWheel=false){if(!std::isfinite(rate)||rate<32000||rate>192000)return false;sr=rate;pitch=pitchWheel;return true;}
 bool reset(float current,float target,float coefficient,int age,bool snapFirst){if(!std::isfinite(current)||!std::isfinite(target)||current< -1||current>1||target< -1||target>1||!std::isfinite(coefficient)||coefficient<0||coefficient>1||age<0)return false;current_=current;target_=target;coefficient_=coefficient;elapsed=age;first=snapFirst;return true;}
 bool event(float target){if(!std::isfinite(target)||target< (pitch?-1.f:0.f)||target>1)return false;target_=target;
  if(pitch){coefficient_=.007f;}else{
   static constexpr float curve[8]={.00001f,.0001f,.0003f,.0007f,.0015f,.003f,.006f,.01f};
   float difference=std::abs(target_-current_);float p=difference*7;int i=int(p),next=i<7?i+1:0;
   if(i>7)return false;float coefficient=curve[i]+(curve[next]-curve[i])*(p-i);
   int interval=std::clamp(elapsed,int(.05f*sr),int(double(sr)*1.5));
   if(difference>.2f&&float(interval)>sr*.5f)coefficient=1;coefficient_=coefficient;
  }
  elapsed=1;if(first){current_=target_;first=false;}return true;
 }
 float process(){current_+=(target_-current_)*coefficient_;if(elapsed<2147483647)++elapsed;return current_;}
 // Settled (current == target, not -0): process() returns current unchanged; frames steps at once (same values, same age).
 bool settledFill(float*out,int frames){if(!(current_==target_)||(current_==0&&std::signbit(current_)))return false;
  for(int i=0;i<frames;i++)out[i]=current_;elapsed=elapsed>2147483647-frames?2147483647:elapsed+frames;return true;}
 // Original snaps stored state at a block boundary, after publishing the final
 // sample. Caller tracks two settling blocks before entering its idle branch.
 bool endBlock(){if(std::abs(target_-current_)<.0001f){current_=target_;return true;}return false;}
 float current()const{return current_;}float target()const{return target_;}float coefficient()const{return coefficient_;}int elapsedSamples()const{return elapsed;}
};
}



// ---- midi_controller_values.h ----

#include <cmath>
namespace spirebridge {
// Raw source IDs differ from public display-menu positions. These transforms
// reproduce the measured finite MIDI input domain; no audio samples are stored.
inline bool midiControllerTarget(int rawSource,int data1,int data2,float&out){
 if(data1<0||data1>127||data2<0||data2>127||rawSource<16||rawSource>22)return false;
 if(rawSource==16){float value=float(data2*127+data1)/8128.f-1.f;out=float(int(value*10000.f))*.0001f;return true;}
 if(rawSource==18){static constexpr int aftertouch[128]={
0,0,1,2,2,3,4,5,5,6,7,8,9,11,12,13,
14,15,17,18,20,22,24,26,27,29,32,34,36,39,42,45,
47,51,54,58,61,66,70,74,79,85,90,95,101,108,114,121,
128,136,144,153,162,171,181,192,203,215,227,241,255,269,285,301,
319,338,356,377,399,421,445,471,497,526,556,587,620,655,692,732,
773,816,862,911,962,1017,1074,1134,1197,1265,1335,1410,1489,1573,1660,1753,
1852,1955,2064,2180,2302,2430,2566,2710,2861,3020,3189,3367,3555,3752,3961,4181,
4415,4661,4922,5196,5486,5792,6115,6456,6816,7195,7595,8018,8464,8935,9434,10000
 };out=float(aftertouch[data1])*.0001f;return true;}
 out=float(int((float(data2)*(1.f/127.f))*10000.f))*.0001f;return true;
}
}



#include <array>
namespace spirebridge {
// Global controller sources raw 16..22 (PitchWheel, ModWheel, Aftertouch, Foot CC4, Breath CC2,
// Expression CC11, Sustain CC64), measured exact against native per-sample source buffers
// (work/general/controller_sources): each event applies at its frame through midiControllerTarget +
// ControllerSmoother; an event repeating the current target is ignored; PitchWheel and Expression snap
// to their first event; endBlock after every callback. Wakeup while no voice is active is NOT measured.
// Allocation-free; buffers valid until the next render.
class ControllerSourceBlock {
 struct Event{int raw,frame;float target;};std::array<Event,256>events{};int count=0;
 std::array<ControllerSmoother,7>smoothers{};std::array<std::array<float,256>,7>buffers{};int frames_=0;bool valid=false,storedPrepared_=false;
 public:
 static int rawSource(int status,int data1){if(status==0xE0)return 16;if(status==0xD0)return 18;if(status!=0xB0)return -1;switch(data1){case 1:return 17;case 4:return 19;case 2:return 20;case 11:return 21;case 64:return 22;}return -1;}
 bool configure(float sampleRate=48000){valid=false;for(int i=0;i<7;i++){if(!smoothers[i].configure(sampleRate,i==0)||!smoothers[i].reset(0,0,0,1<<30,i==0||i==5))return false;buffers[i].fill(0);}count=0;frames_=0;storedPrepared_=false;valid=true;return true;}
 // Preset-only initialization, before any callback/events. UI values quantize
 // the bipolar/unipolar target at 1e-4 precision; nonzero stored sources have
 // already consumed their first-event snap and restart the event age at1.
 bool prepareStoredWheels(float wheel,float mod){if(!valid||storedPrepared_||frames_||count||!std::isfinite(wheel)||!std::isfinite(mod)||wheel<0||wheel>1||mod<0||mod>1)return false;
  float targets[2]={float(int((wheel*2.f-1.f)*10000.f))*.0001f,float(int(mod*10000.f))*.0001f};
  for(int i=0;i<2;i++)if(targets[i]!=0&&!smoothers[i].reset(targets[i],targets[i],0,1,false))return false;storedPrepared_=true;return true;}
 // Live stored wheel parameter (public 720 bend_wheel / 721 mod_wheel): the same quantized target as a stored value,
 // delivered like a controller event at the start of the next block.
 float pendingWheel_[2]{-2,-2};
 bool setStoredWheel(int i,float v){if(!valid||i<0||i>1||!std::isfinite(v)||v<0||v>1)return false;pendingWheel_[i]=i==0?float(int((v*2.f-1.f)*10000.f))*.0001f:float(int(v*10000.f))*.0001f;return true;}
 // Returns false for messages that are not one of the seven controller sources.
 bool enqueue(int status,int data1,int data2,int frame){int raw=rawSource(status,data1);float target;if(!valid||raw<0||frame<0||frame>255||count==256||(count&&frame<events[count-1].frame)||!midiControllerTarget(raw,data1,data2,target))return false;events[count++]={raw,frame,target};return true;}
 bool render(int frames){if(!valid||frames<1||frames>256||(count&&events[count-1].frame>=frames))return false;int e=0;
  for(int i=0;i<2;i++)if(pendingWheel_[i]>-2){if(pendingWheel_[i]!=smoothers[i].target())smoothers[i].event(pendingWheel_[i]);pendingWheel_[i]=-2;}
  (void)e;/* Smoothers are independent: each runs its own events in frame order (same per-sample sequence as before). */
  for(int i=0;i<7;i++){bool has=false;for(int k=0;k<count;k++)has|=events[k].raw-16==i;auto&sm=smoothers[i];
   if(!has&&sm.settledFill(buffers[i].data(),frames))continue;
   int k=0;for(int f=0;f<frames;f++){while(k<count&&events[k].frame==f){if(events[k].raw-16==i&&events[k].target!=sm.target())sm.event(events[k].target);k++;}buffers[i][f]=sm.process();}}
  for(auto&s:smoothers)s.endBlock();count=0;frames_=frames;return true;}
 void bind(MatrixSources&sources)const{if(!frames_)return;for(int i=0;i<7;i++)sources.channel[15+i]=buffers[i].data();}
 const float*buffer(int raw)const{return raw>=16&&raw<=22?buffers[raw-16].data():nullptr;}
};
}




#include <memory>
namespace spirebridge {
// Scoped voice owner: native-style MIDI/ENV routers drive VoiceGraph voices that share one
// PhasePool per oscillator, one PitchLookup and one PreparedMatrix. Voices render in index order,
// each voice's in-block triggers applied inside its own render (native wrapper 0x339100 order).
// A voice is rendered for the whole block iff its ENV1 was active at any point of the block (stage !=
// Idle before or after the router processed it) — native gate *[cfg+0x1b0][i]. Measured: OSC phase
// keeps advancing in a silent Sustain=0 hold, the block in which Release ends is still processed and
// the next one is not (work/general/voice_gate).
// LFO1-4 run per voice (forms0..51 of lfo.h) only while that voice is rendered; NoteOn uses the
// retrigger group trigger[1] (resets on every mono (re)trigger like ENV, work/general/lfo_phase),
// Phase>=.03 -> fixedPhase; free phase keeps running except fresh >1s gaps,
// which draw from one shared LFO phase pool per node. Buffers feed matrix
// sources 9-12. Global/mono LFO uses shared lane16 before audio voices; source-use2 additionally forces global idle processing. Free phase uses owner-clock/fresh long-gap shared-pool restarts; sync remains unproved.
// NOT a complete preset player: global controller wakeups/automation and WT remain.
// Optional stationary shared FX/output use prepareSharedPostChain after voice summation.
// Construct and configure off the audio thread (tables, ~1 MiB of voices); render is allocation-free.
class VoiceEngine {
 std::unique_ptr<VoiceGraph[]>voices{new VoiceGraph[17]};PhasePool pools[4];NoteDriftPool noteDrift_;bool drift_=false;PitchLookup lookup;PreparedWaves waves_;PreparedMatrix matrix;MatrixRefreshSchedule refresh;
 std::unique_ptr<SharedPostChain> post_;bool requirePost_=false,hasFM_=false;float postL_[256]{},postR_[256]{},postEq_[9][256]{};
 float phaseElapsed_=0,lastNoteClock_=0;int queuedNoteOns_=0,arpGeneratedOns_=0;bool nativeSourceStartup_=false,startupCallback_=false,callbackStarted_=false,presetReleasePending_=false;int presetReleaseFrames_=0;
 ArpStepScheduler arp_;
 struct ArpKeyEvent {int note,velocity,frame;};
 std::array<ArpKeyEvent,256> arpInput_{};
 std::array<int,128> arpKeys_{},arpVelocity_{};
 std::array<bool,128> arpDeferred_{};
 bool arpPedal_=false;
 static constexpr int arpPedalEvent=128;
 int arpInputCount_=0,arpHeldCount_=0;
 bool arpEnabled_=false,arpChord_=false;
 float arpLength_=.5f,arpSwing_=.5f;
 float arpStepBuffer_[256]{};
 int arpPhraseStart_=-1;

 bool arpRoutesAllowed(const PreparedMatrix& m)const{
  if(m.sourceUsage(24)){
   if(!arpEnabled_&&!arpPrepared_)return false; /* ArpStep with the Arp Off needs the prepared shadow arpeggiator */
   for(int target=1;target<230;target++)for(int i=0;i<m.count(target);i++){
    const auto& route=m.routes(target)[i];
    const bool supported=target<=4||target==215||target==216||(target>=217&&target<=220)||(target>=50&&target<=79&&(target-50)%8<6)||target==221||target==222||target==223||(target>=224&&target<=227)||target==228||target==229||(target>=82&&target<=107&&(target-82)%7<=4)||(target>=110&&target<=154&&requirePost_)||
                         (target>=5&&target<=49);
    if(!supported){
     if(route.source==24)return false;
     for(int j=0;j<route.depthCount;j++)
      if(route.depth[j].source1==24||route.depth[j].source2==24)return false;
    }
   }
  }
  for(int target:{215,216})for(int i=0;i<m.count(target);i++){
   const auto& route=m.routes(target)[i];
   /* Arp Off: a gate/swing route is inert while the prepared Arp is off and is read once it is switched on
      (stage 8: factory BA Static, ModWheel -> Arp gate with the Arp Off). */
   if((!arpEnabled_&&!arpPrepared_)||route.source<0||route.source>31)return false;
   for(int d=0;d<route.depthCount;d++){
    const auto& depth=route.depth[d];
    for(int source:{depth.source1,depth.source2})
     if(source!=-1&&(source<0||source>31))return false;
   }
  }
  return true;
 }
 void bindLfoProvenance(MatrixSources&s,int voice,bool globalOnly=false)const{
  for(int i=0;i<4;i++){int owner=globalOnly||(polyMode&&lfoBase[i].global)?16:voice;
   s.exceptionalLfo[i]=lfoEnabled[i]&&lfoHasExceptional_[owner][i]?lfoExceptional_[owner][i]:nullptr;}
 }
 bool renderArp(int frames){
  arpPhraseStart_=-1;
  if(arpInputCount_&&arpInput_[arpInputCount_-1].frame>=frames)return false;
  if(matrixBound&&(matrix.count(215)||matrix.count(216))){
   MatrixSources sources;
   if(!(polyMode?poly.bindSources(16,sources,frames):mono.bindSources(sources,frames)))return false;
   sources.frames=frames;controllers.bind(sources);
   if(macrosEnabled_)macros_.bind(sources);
   sources.channel[24]=arpStepBuffer_;
   for(int osc=0;osc<4;osc++)sources.channel[osc]=voices[16].oscillatorSource(osc);
   for(int lfo=0;lfo<4;lfo++)if(lfoEnabled[lfo])sources.channel[8+lfo]=lfoBuffers[16][lfo];bindLfoProvenance(sources,16,true);
   for(int step=0;step<2;step++)if(steppers_[step].prepared)sources.channel[22+step]=steppers_[step].buffers[16];
   float length=arpLength_,swing=arpSwing_;
   if((matrix.count(215)&&!evaluateModulationScalar(arpLength_,matrix_curve_type[215],
        matrix.routes(215),matrix.count(215),sources,length))||
      (matrix.count(216)&&!evaluateModulationScalar(arpSwing_,matrix_curve_type[216],
        matrix.routes(216),matrix.count(216),sources,swing))||
      !arp_.setGateControls(length,swing))return false;
#ifdef SPIREBRIDGE_ARP_GATE_DIAGNOSTIC
   SPIREBRIDGE_ARP_GATE_DIAGNOSTIC(length,swing,sources,frames);
#endif
  }else if(!arp_.setGateControls(arpLength_,arpSwing_))return false;
  const bool wasHeld=arpHeldCount_>0;
  int first=frames;
  auto removeKey=[&](int note){
   auto* end=arpKeys_.data()+arpHeldCount_;
   auto* key=std::find(arpKeys_.data(),end,note);
   if(key!=end){std::move(key+1,end,key);--arpHeldCount_;}
   arpVelocity_[note]=0;
  };
  for(int i=0;i<arpInputCount_;i++){
   const auto& event=arpInput_[i];
   if(event.note==arpPedalEvent){
    arpPedal_=event.velocity>=64;
    if(!arpPedal_)for(int note=0;note<128;note++)if(arpDeferred_[note]){
     removeKey(note);arpDeferred_[note]=false;
    }
    continue;
   }
   if(!event.velocity&&arpPedal_){
    arpDeferred_[event.note]=arpVelocity_[event.note]>0;
    continue;
   }
   removeKey(event.note);
   arpDeferred_[event.note]=false;
   if(event.velocity){
    arpVelocity_[event.note]=event.velocity;
    arpKeys_[arpHeldCount_++]=event.note;
    first=std::min(first,event.frame);
   }
  }
  if(arpInputCount_)arp_.updateCandidates(arpKeys_.data(),arpHeldCount_,arpVelocity_);
  arpInputCount_=0;
  auto enqueueGenerated=[&](int note,int velocity,int packed,int frame){if(arpShadow_)return true;
   if(velocity>0||packed==arpSilentStart)arpGeneratedOns_++;
   return polyMode?poly.enqueueArp(note,velocity,packed,frame):mono.enqueueArp(note,velocity,packed,frame);
  };
  if(!arpHeldCount_){
   bool ok=true;
   arp_.stop([&](int note,int velocity,int packed){ok=enqueueGenerated(note,velocity,packed,0)&&ok;});
   for(int f=0;f<frames;f++)arpStepBuffer_[f]=arp_.nextSourceSample();
   return ok;
  }
  /* Shadow (Arp Off): with an ArpStep route enabled live, every new key restarts the phrase at its own frame (measured,
     new_arpstep_route_off); routed from the preset load it is an ordinary arpeggiator: held keys join without a restart
     (stage 8, factory FX Mystery / FX Glitch Worm, exact). */
  const bool shadowRt=wasHeld&&arpShadow_&&arpShadowLiveRoute_&&first<frames;
  if(shadowRt)for(int f=0;f<first;f++)arpStepBuffer_[f]=arp_.nextSourceSample();
  if(!wasHeld||shadowRt){arp_.trigger();arpPhraseStart_=first;}
  const int root=arpKeys_[arpHeldCount_-1];
  for(int f=0;f<(wasHeld?0:first);f++)arpStepBuffer_[f]=arp_.nextSourceSample();
  for(int f=(wasHeld&&!shadowRt)?0:first;f<frames;f++){
   bool ok=true;
   auto emit=[&](int note,int velocity,int packed){
    ok=enqueueGenerated(note,velocity,packed,f)&&ok;
   };
   if(arpChord_)arp_.processChord(arpVelocity_,emit);
   else arp_.process(root,arpVelocity_[root],emit);
   arpStepBuffer_[f]=arp_.nextSourceSample();
   if(!ok)return false;
  }
  return true;
 }
 struct StepperSource {
  StepperClock clocks[17];
  std::array<StepperCurve,16> curves;
  float buffers[17][256]{};
  float increment=0,bpm=110,rate=0,time=0;
  float raw[104]{}; // public Stepper parameters 442..545 (Stepper2 546..649) as last set; End edits are stored only
  int division=0,mode=0;
  int first=0,last=15;
  bool prepared=false,global=false,loop=true,retrigger=true,hostAligned=false;
 };
 StepperSource steppers_[2];
 float stepperPpq_=0;

 bool stepperRoutesAllowed(const PreparedMatrix& m)const{
  for(int i=0;i<2;i++){
   if((m.sourceUsage(22+i)||m.count(222+i))&&!steppers_[i].prepared)return false;
   for(int j=0;j<m.count(222+i);j++){
    const auto& route=m.routes(222+i)[j];
    if(route.source<0||route.source>31||(route.source==24&&!arpEnabled_))return false;
    for(int d=0;d<route.depthCount;d++){
     const auto& depth=route.depth[d];
     for(int source:{depth.source1,depth.source2}){
      if(source!=-1&&(source<0||source>31||(source==24&&!arpEnabled_)))return false;
     }
    }
   }
  }
  if(!m.sourceUsage(22)&&!m.sourceUsage(23))return true;
  for(int target=1;target<230;target++)for(int i=0;i<m.count(target);i++){
   const auto& route=m.routes(target)[i];
   auto isStepper=[](int source){return source==22||source==23;};
   const bool supported=target<=4||(target>=215&&target<=220)||(target>=50&&target<=79&&(target-50)%8<6)||target==221||target==222||target==223||(target>=224&&target<=227)||target==228||target==229||(target>=82&&target<=107&&(target-82)%7<=4)||(target>=110&&target<=154&&requirePost_)||
                        (target>=5&&target<=49);
   if(isStepper(route.source)&&!supported)return false;
   for(int j=0;j<route.depthCount;j++)
    for(int source:{route.depth[j].source1,route.depth[j].source2})
     if(isStepper(source)&&!supported)return false;
  }
  return true;
 }
 bool stepperPostReader(int i)const{
  if(!matrixBound)return false;
  auto reads=[&](int target){for(int r=0;r<matrix.count(target);r++){const auto& route=matrix.routes(target)[r];
   if(route.source==22+i)return true;for(int d=0;d<route.depthCount;d++)if(route.depth[d].source1==22+i||route.depth[d].source2==22+i)return true;}return false;};
  for(int target=110;target<=154;target++)if(reads(target))return true;
  // Indirectly: a control of an LFO whose shared lane a shared target reads (source use 2), FX Random DP.
  /* ...or of a global (Mono) LFO, which runs on the shared lane whoever reads it (stage 8, CH Spin: local Stepper1 ->
     LFO2 rate with LFO2 Mono, exact). */
  for(int l=0;l<4;l++)if(matrix.sourceUsage(8+l)==2||(polyMode&&lfoEnabled[l]&&lfoBase[l].global))
   for(int target=82+7*l;target<89+7*l;target++)if(reads(target))return true;
  return false;
 }
 bool renderSteppers(int frames,int first,const bool* gates){
  for(int i=0;i<2;i++)if(steppers_[i].prepared)
   for(int v=first;v<17;v++)voiceExternal[v].channel[22+i]=steppers_[i].buffers[(steppers_[i].global||arpEnabled_)?16:v];
  for(int i=0;i<2;i++)if(matrixBound&&matrix.sourceUsage(22+i)){
   auto& stepper=steppers_[i];
   float increment=stepper.increment;
   int division=stepper.division;
   const int target=222+i,count=matrix.count(target);
   if(count){
    auto source=voiceExternal[16];source.frames=frames;
    if(macrosEnabled_)macros_.bind(source);
    float depthSamples[32]{};
    if(frames>=2)for(int raw=0;raw<32;raw++)if(source.channel[raw])depthSamples[raw]=source.channel[raw][frames-2];
    // Local poly sources are absent from the shared rate node's depth view.
    if(polyMode&&!arpEnabled_)for(int step=0;step<2;step++)
     if(!steppers_[step].global)depthSamples[22+step]=0;
    float value;
    if(!evaluateModulationScalar(stepper.mode?0.f:stepper.rate,matrix_curve_type[target],
                                 matrix.routes(target),count,source,value,false,depthSamples))return false;
    if(stepper.mode)division=int(std::min(.020160001f,stepper.time+value*.020160001f)*999.98999f);
    increment=StepperClock::increment(stepper.mode,value,division,stepper.bpm,sr);
   }
   /* Synced Stepper on the Arp's division takes the Arp swing (odd/even step lengths), also with the Arp Off; other
      divisions are unswung (stage 8, factory FX Lift Up 1 and divisions 10/12/14/16 x swing 0/.2/1, exact). */
   float oddIncrement=-1.f;
   if(stepper.mode!=0&&arpRawLoaded_){using namespace parameter;const float speed=arpRaw_[arp_speed-arp_on],swing=arpRaw_[arp_swing-arp_on];
    if(std::isfinite(speed)&&std::isfinite(swing)&&division==std::min(20,int(speed*999.98999f))){const float shaped=swing*.6f;
     const float even=increment/(shaped+.7f);oddIncrement=increment/(1.3f-shaped);increment=even;}}
   // With Arp enabled, native local Stepper lanes alias the phrase clock.
   const bool shared=stepper.global||arpEnabled_;
   for(int v=shared?16:first;v<17;v++){
    if(v!=16&&!gates[v])continue;
    // Poly per-voice lanes: the shared lane does not run (measured: a live Mono switch reads it frozen until the next trigger),
    // unless a shared post/FX target (110..154) reads this Stepper: then Native advances it (stage 8, BA Robo Generation, exact).
    if(v==16&&!shared&&polyMode&&!stepperPostReader(i))continue;
    // Depth-only sources hold while idle, except under Arp: its shared lane
    // publishes the initial curve before the first input note.
    if(v==16&&gates&&!arpEnabled_&&matrix.sourceUsage(22+i)==1&&!gates[16])continue;
    for(int f=0;f<frames;f++){
     const auto& frame=polyMode?poly.frame(v,f):mono.frame(f);
     auto& clock=stepper.clocks[v];
     // The shared lane restarts with the input phrase, independently of arp notes.
     const bool trigger=arpEnabled_&&v==16?f==arpPhraseStart_:(frame.packedTrigger&4)!=0;
     if(trigger&&stepper.hostAligned)
      clock.align(stepperPpq_,f,stepper.bpm,sr,division,stepper.first,stepper.last);
     const auto p=clock.process(increment,stepper.first,stepper.last,
                                stepper.loop,trigger,stepper.retrigger,oddIncrement);
     stepper.buffers[v][f]=stepper.curves[p.index].sample(p.phase);
    }
   }
   for(int v=first;v<17;v++)
    voiceExternal[v].channel[22+i]=stepper.buffers[shared?16:v];
  }
  return true;
 }
 MacroSourceBlock macros_;
 MicroTuning microTuning_;bool microTuningPrepared_=false;
 bool macrosEnabled_=false;
 bool macroPublished_[17]{};
 /* Before a voice publishes its own macro outputs it sees a macro only when a shared target evaluated BEFORE the voices
    reads it (Arp 215/216, Macro 217..220, Glide 221, Stepper rate 222/223, global pitch 228, global LFO rate 229; measured
    2026-11-13). Post/FX targets (110..154) are evaluated after the voices and do not make it visible (stage 8: factory
    DR Kick Maker, DR BreakBT Kick, SY NordChorder, PL What The Pluck, PD Heaven Like: exact). Per macro, not all four. */
 bool macroPreVoice(int raw)const{
  auto pre=[](int t){return (t>=215&&t<=223)||t==228||t==229;};
  for(int t=215;t<230;t++){if(!pre(t))continue;for(int r=0;r<matrix.count(t);r++){const auto&route=matrix.routes(t)[r];if(route.source==raw)return true;
   for(int d=0;d<route.depthCount;d++)if(route.depth[d].source1==raw||route.depth[d].source2==raw)return true;}}
  return false;}
 void bindVisibleMacros(int voice,MatrixSources&src)const{macros_.bind(src);if(voice==16||macroPublished_[voice])return;for(int raw=25;raw<=28;raw++)if(!macroPreVoice(raw))src.channel[raw]=nullptr;}
 bool macroVisibleBeforeVoice(int voice)const{if(voice==16||macroPublished_[voice])return true;for(int raw=25;raw<=28;raw++)if(macroPreVoice(raw))return true;return false;}
 static bool usesMacros(const PreparedMatrix& m) {
  for(int i=25;i<=28;i++) if(m.sourceUsage(i)) return true;
  return false;
 }
 bool macroRoutesAllowed(const PreparedMatrix& m) const {
  auto isMacro=[](int source){return source>=25&&source<=28;};
  for(int target=1;target<230;target++) for(int i=0;i<m.count(target);i++) {
   const auto& route=m.routes(target)[i];
   const bool macroTarget=target>=217&&target<=220;
   if(isMacro(route.source)&&!macroTarget&&!(target>=110&&target<=154&&requirePost_)&&
      !(target>=1&&target<=4)&&target!=221&&target!=228&&target!=229&&target!=215&&target!=216&&target!=222&&target!=223&&!(target>=50&&target<=79&&(target-50)%8<6)&&!(target>=82&&target<=107&&(target-82)%7<=4)&&!(target>=224&&target<=227)&&!(target>=5&&target<=49)) return false;
  }
  return true;
 }
 bool matrixAllowed(const PreparedMatrix&m)const{if(!arpRoutesAllowed(m)||!stepperRoutesAllowed(m)||!macroRoutesAllowed(m))return false;for(int i=0;i<4;i++)if(m.sourceUsage(i)==2&&!nativeSourceStartup_)return false;for(int i=0;i<4;i++)if(m.sourceUsage(8+i)&&!lfoEnabled[i])return false;if(!voices[0].allowsMatrix(m))return false;if(post_&&!post_->nativeControlStartup())for(int t=110;t<=144;t++)if(m.count(t))return false;return !post_||(postMatrixAllowed(m)&&post_->canBindMatrix(m));}
 static bool postMatrixAllowed(const PreparedMatrix&m){for(int target=109;target<=154;target++)if(target<145&&(target<110||target>144)&&m.count(target))return false;return true;}
 MonoControlRouter mono;PolyControlRouter poly;bool polyMode=false,valid=false,matrixBound=false;float cfgGlide_=0;int cfgShape_=0,cfgUses_[4]{2,2,2,2},drain_=0,familyMode_=0,familyCount_=1;bool cfgAnti_=false,familyPrepared_=false;bool isPolyVoice(int v)const{return drain_?v<16:polyMode;}float sr=48000;float scratch[512]{};bool wasActive[17]{};bool priorSharedGate_=false;float glideStepperDepth_[2]{};Lfo lfos[17][4];ParameterSmoother lfoMorphS_[4],lfoSymmetryS_[4];LfoPhasePool lfoPools[4];ControllerSourceBlock controllers;float bendUp=2,bendDown=2,tuning_=0,glideBase_=0,glideControl_=0,glideEdited_=0,shiftKnob_=.5f,fineKnob_=.5f;EnvelopeSettings envSettings[4];float lfoBuffers[17][4][256]{};int lfoBufferFrames_[17][4]{};bool lfoExceptional_[17][4][256]{},lfoHasExceptional_[17][4]{};MatrixSources voiceExternal[17];const MatrixSources*voiceExternalPtr[17]{};bool lfoEnabled[4]{};
 public:
 explicit VoiceEngine(bool nativeGrid=true):waves_(nativeGrid){}
 // voiceMode 0..3 mono, 4/5 poly (native voice-mode numbers); voiceCount 1..16 for poly; sourceUses per ENV (0/1/2).
 // editableWaveMix prepares both endpoints off RT for every enabled oscillator.
 // It does not enable disabled sources or permit concurrent/realtime configure.
 bool configure(const VoiceGraphSettings&inputGraph,int voiceMode,int voiceCount,float glideKnob,int glideShape,bool antiClick,const EnvelopeSettings*envelopes,const int*sourceUses,float sampleRate=48000,bool editableWaveMix=false){
  VoiceGraphSettings graph=inputGraph;
  if(editableWaveMix)for(auto&o:graph.oscillators)if(o.enabled){o.dynamicWtMix=true;if(o.type==0)o.preciseClassicPrimary=true;}
  valid=false;for(auto& stepper:steppers_)stepper={};stepperPpq_=0;arp_={};arpEnabled_=false;arpInputCount_=arpHeldCount_=0;arpVelocity_.fill(0);arpDeferred_.fill(false);arpPedal_=false;macros_.reset();for(bool& published:macroPublished_)published=false;macrosEnabled_=matrixBound;glideBase_=glideControl_=glideKnob;glideEdited_=0;priorSharedGate_=false;for(float& value:glideStepperDepth_)value=0;tuning_=0;microTuningPrepared_=false;microTuning_.prepare(nullptr,0);shiftKnob_=fineKnob_=.5f;nativeSourceStartup_=startupCallback_=callbackStarted_=presetReleasePending_=false;queuedNoteOns_=0;hasFM_=false;drift_=graph.drift;mono.bindDriftPool(&noteDrift_);poly.bindDriftPool(&noteDrift_);mono.setDrift(drift_);poly.setDrift(drift_);for(const auto&o:graph.oscillators)if(o.enabled&&usesSelectedOwner(o)){hasFM_=true;}post_.reset();requirePost_=graph.externalPost;if(!envelopes||!lookup.prepare(sampleRate))return false;for(int e=0;e<4;e++)envSettings[e]=envelopes[e];sr=sampleRate;polyMode=voiceMode>=4;
  cfgVoiceCount_=voiceCount;  cfgGlide_=glideKnob;cfgShape_=glideShape;cfgAnti_=antiClick;for(int e=0;e<4;e++)cfgUses_[e]=sourceUses?sourceUses[e]:2;familyPrepared_=false;drain_=0;
  if(voiceMode>5)return false;arp_.setVoiceMode(voiceMode);if(polyMode){if(!poly.configure(voiceMode,voiceCount,glideKnob,glideShape,antiClick,envelopes,sourceUses,sampleRate))return false;}
  else if(!mono.configure(voiceMode,glideKnob,glideShape,antiClick,envelopes,sampleRate,sourceUses))return false;
  VoiceGraphSettings s=graph;s.antiClick=antiClick;s.nativePhase=true;s.polyManyVoices=polyMode&&voiceCount!=1;
  graphSettings_=s;
  if(matrixBound&&(!fixedSineMatrixAllowed(s,matrix)||!matrixAllowed(matrix)))return false;
  PhasePool*bind[4]={&pools[0],&pools[1],&pools[2],&pools[3]};
  for(int v=0;v<17;v++){if(!voices[v].configure(s,sampleRate,&waves_))return false;voices[v].bindPhasePools(bind);if(!voices[v].bindMatrix(matrixBound?&matrix:nullptr))return false;}
  if(!controllers.configure(sampleRate))return false;
  valid=true;return true;}
 // Optional shared chain. Prepare off RT after configure(); global volume145
 // and EQ146..154 accept current global source vectors; FX110..144 require
 // nativeControlStartup. Other FX matrix routes refuse.
 // Voice shaping/filter/ENV routes still work. Live global FX edits require preparation
 // off RT; seamless state-preserving automation remains separate work.
 bool prepareSharedPostChain(const float*p,int count,float bpm=110,const PostChainStart&start={}){
  if(!valid)return false;PreparedMatrix check;if(!check.compile(p,count)||!postMatrixAllowed(check)||(matrixBound&&!postMatrixAllowed(matrix)))return false;
  auto candidate=std::make_unique<SharedPostChain>();if(!candidate->prepare(p,count,sr,bpm,start,&check))return false;
  if(matrixBound&&!candidate->canBindMatrix(matrix))return false;post_=std::move(candidate);requirePost_=true;for(int v=0;v<17;v++)voices[v].setPostProcessing(false);return true;
 }
 bool prepareNativeSourceStartup(){if(!valid||callbackStarted_)return false;for(int v=0;v<17;v++)if(!voices[v].prepareNativeSourceStartup())return false;nativeSourceStartup_=startupCallback_=true;return true;}
 // Off RT, before the switch: target model/unison count of one source (see VoiceGraph::prepareAlternateSource).
 bool prepareAlternateSource(int index,GraphOscillator o,bool editableWaveMix=false){if(!valid||index<0||index>=4)return false;if(editableWaveMix){o.dynamicWtMix=true;if(o.type==0)o.preciseClassicPrimary=true;}
  for(int v=0;v<17;v++)if(!voices[v].prepareAlternateSource(index,o,&waves_))return false;return true;}
 // Live OSC Type / Unison count / Unison chord (public 25,36,37 +19*osc): a two-phase edit. The editor prepares the
 // alternate source off RT (prepareAlternateSource with the edited oscillator); the queued edit switches only when the
 // prepared source matches the requested model, otherwise it is refused. Same switch as a preset model change.
 bool switchSourceModel(int index,int type,int count,int octaveMode){if(!valid||index<0||index>=4)return false;
  const GraphOscillator*o=voices[0].alternateSource(index);if(!o||o->type!=type||o->count!=count||o->octaveMode!=octaveMode)return false;return switchToAlternateSource(index);}
 // Live OSC Ana (public 40+19*osc): used by the next note-on phase draw.
 bool setOscillatorAnalog(int index,float v){if(!valid||index<0||index>=4||!std::isfinite(v)||v<0||v>1)return false;for(int k=0;k<17;k++)voices[k].setOscillatorAnalog(index,v);return true;}
 bool switchToAlternateSource(int index){if(!valid||index<0||index>=4)return false;for(int v=0;v<17;v++)if(!voices[v].switchToAlternateSource(index))return false;hasFM_=true;return true;}
 // OSC mute (public 438..441): Native silences at once; unmuting needs a source prepared at configure.
 bool setOscillatorMute(int index,bool mute){if(!valid||index<0||index>=4)return false;for(int v=0;v<17;v++)if(!mute&&!voices[v].sourcePrepared_[index])return false;return setSourceEnabled(index,!mute);}
 // Stage 7: live enabling of a source silent at load (VoiceGraph::prepareDormantSource / enableDormantSource).
 bool prepareDormantSource(int index,GraphOscillator o,bool editableWaveMix=true){if(!valid||index<0||index>=4)return false;o.enabled=true;
  if(editableWaveMix){o.dynamicWtMix=true;if(o.type==0)o.preciseClassicPrimary=true;}
  for(int v=0;v<17;v++)if(!voices[v].prepareDormantSource(index,o,&waves_))return false;return true;}
 bool sourcePrepared(int index)const{return index>=0&&index<4&&voices[0].sourcePrepared_[index];}
 bool dormantReady(int index)const{return index>=0&&index<4&&voices[0].dormantReady(index);}
 bool enableDormantSource(int index){if(!valid||index<0||index>=4)return false;for(int v=0;v<17;v++)if(!voices[v].dormantReady(index))return false;
  for(int v=0;v<17;v++)if(!voices[v].enableDormantSource(index))return false;hasFM_=true;return true;}
 bool setSourceEnabled(int index,bool on){if(!valid||index<0||index>=4)return false;for(int v=0;v<17;v++)if(!voices[v].setSourceEnabled(index,on))return false;return true;}
 bool coldStartSource(int index){if(!valid||index<0||index>=4)return false;for(int v=0;v<17;v++)if(!voices[v].coldStartSource(index))return false;return true;}
 bool hasSharedPostChain()const{return bool(post_);}
 bool clearPostForPreset(){return post_&&post_->clearForPreset();}
 // Optional LFO1-4 settings (nullptr entries disable that LFO); call off the audio thread.
 LfoSettings lfoBase[4];float lfoScratch[3][256]{},phaseStart[4]{};bool phaseRouted[4]{};
 // Native cold controls: Morph starts24 Hz, Symmetry240; >=.5 target jumps to240.
 bool configureLfos(const LfoSettings*const*settings){for(int i=0;i<4;i++){lfoEnabled[i]=settings&&settings[i];if(!lfoEnabled[i])continue;lfoBase[i]=*settings[i];lfoMorphS_[i].reset(0,44100,24);lfoMorphS_[i].setTarget(lfoBase[i].morph);lfoSymmetryS_[i].reset(0,44100,240);lfoSymmetryS_[i].setTarget(lfoBase[i].symmetry);lfoBase[i].drift=drift_;const HarmonicWave*previous=nullptr,*center=nullptr,*next=nullptr;if(settings[i]->form>=5&&settings[i]->form<=51){int wave=settings[i]->form-3,p=wave==2?48:wave-1,n=wave==48?2:wave+1;if(!waves_.prepare(p)||!waves_.prepare(wave)||!waves_.prepare(n))return false;previous=waves_.get(p);center=waves_.get(wave);next=waves_.get(n);}for(int v=0;v<17;v++){lfoBufferFrames_[v][i]=0;lfoHasExceptional_[v][i]=false;std::fill_n(lfoExceptional_[v][i],256,false);lfos[v][i].bindFactoryWaves(previous,center,next);if(!lfos[v][i].configure(lfoBase[i],sr))return false;}}return true;}
 bool setDrift(bool enabled){drift_=enabled;mono.setDrift(enabled);poly.setDrift(enabled);for(int i=0;i<4;i++)if(lfoEnabled[i]){lfoBase[i].drift=enabled;for(int v=0;v<17;v++)if(!lfos[v][i].configure(lfoBase[i],sr))return false;}return true;}
 // LFO tempo only; other transport consumers remain separate. Serialized control
 // update preserves phase/fade/random histories and never prepares wave models.
 // Host tempo change (between blocks): every tempo consumer. Native ignores seek and play/stop (measured 2026-11-15).
 bool setHostTempo(float bpm){if(!valid||!std::isfinite(bpm)||bpm<1||bpm>1000)return false;return setLfoTempo(bpm)&&setArpeggiatorTempo(bpm)&&setStepperTempo(bpm)&&(!post_||post_->setTempo(bpm));}
 bool setLfoTempo(float bpm){if(!std::isfinite(bpm)||bpm<=0)return false;for(int i=0;i<4;i++)if(lfoEnabled[i]){lfoBase[i].bpm=bpm;for(int v=0;v<17;v++)if(!lfos[v][i].configure(lfoBase[i],sr))return false;}return true;}
 // Compile matrix routes from the 725 public parameters now (load path); live edits go through
 // parameterChanged + the native ten-callback countdown.
 // ENV knob routes (raw 50..55+8n) are applied inside the routers with the measured ordering; the
 // poly variant reuses the mono rule per voice (poly itself not measured separately).
 void bindMatrixEverywhere(){for(int v=0;v<17;v++)voices[v].bindMatrix(matrixBound?&matrix:nullptr);mono.bindEnvelopeModulation(matrixBound?&matrix:nullptr,envSettings);poly.bindEnvelopeModulation(matrixBound?&matrix:nullptr,envSettings);}
 bool loadMatrix(const float*parameters,int count){PreparedMatrix check;if(!check.compile(parameters,count)||!matrixAllowed(check))return false;refresh.loaded();macrosEnabled_=true;matrixBound=matrix.compile(parameters,count);bindMatrixEverywhere();return matrixBound;}
 void parameterChanged(int id){refresh.parameterChanged(id);}
 // Live route depth/velocity: caller has already stored the value in the parameter array it passes to render().
 // Live glide knob (public 5): same callback-start scalar evaluation as a matrix glide route (NoteOn keeps the previous step).
 // Live velocity response (public 8): per-sample amp scaling read from settings, all lanes.
 bool setVelocityResponse(float v){if(!valid||!std::isfinite(v)||v<0||v>1)return false;for(int i=0;i<17;i++)if(!voices[i].setVelocityResponse(v))return false;return true;}
 bool setGlide(float knob){if(!valid||!std::isfinite(knob)||knob<0||knob>1)return false;glideBase_=knob;glideEdited_=1;return true;}
 // Live route topology: accepted only when the whole edited matrix compiles and every source/target it needs is prepared
 // (otherwise the deferred rebuild would have to stop the engine). Compiles into a scratch matrix; no allocation.
 PreparedMatrix routeCheck_;VoiceGraphSettings graphSettings_{};
 bool setRouteTopology(int id,const float*parameters,int count){if(!valid||!matrixBound||!isMatrixRouteParameter(id)||!parameters)return false;
  if(!routeCheck_.compile(parameters,count)||!matrixAllowed(routeCheck_)||!fixedSineMatrixAllowed(graphSettings_,routeCheck_))return false;refresh.parameterChanged(id);return true;}
 bool setRouteAmount(int id){if(!valid||!matrixBound||!isMatrixRouteParameter(id))return false;refresh.parameterChanged(id);return true;}
 // Quiescent load path only, before notes/callbacks. Stable borrowed addresses.
 bool prepareWaveForEditing(int id){
  if(!valid||callbackStarted_||queuedNoteOns_||id<0||id>48)return false;
  return waves_.prepare(id)&&waves_.prepare(id==48?0:id+1)&&(id==0?waves_.preparePrimary():waves_.prepare(id-1));
 }
 bool selectPreparedWave(int index,int id){
  if(!valid)return false;
  for(int v=0;v<17;v++)if(!voices[v].canSelectPreparedWave(index,id))return false;
  for(int v=0;v<17;v++)if(!voices[v].selectPreparedWave(index,id))return false;
  return true;
 }
 // Prepared waves/source owner must already cover both ends of Wave Mix.
 bool setWaveMix(int index,float value){
  if(!valid)return false;
  for(int v=0;v<17;v++)if(!voices[v].canSetWaveMix(index,value))return false;
  for(int v=0;v<17;v++)if(!voices[v].setWaveMix(index,value))return false;
  return true;
 }
 // Stable unison count/octave mode; layout controls without resetting phases.
 bool setUnisonControls(int index,float detune,float density,float width){
  if(!valid||index<0||index>=4)return false;
  for(float value:{detune,density,width})if(!std::isfinite(value)||value<0||value>1)return false;
  for(int v=0;v<17;v++)if(!voices[v].setUnisonControls(index,detune,density,width))return false;
  return true;
 }
 // Serialized octave/coarse/fine edit, preserving the existing voice graph.
 bool setOscillatorTuning(int index,float octave,float coarse,float fine){
  float semitones;if(!valid||index<0||index>=4||!oscillatorTuning(octave,coarse,fine,semitones))return false;
  for(int v=0;v<17;v++)if(!voices[v].setOscillatorTuning(index,octave,coarse,fine))return false;
  return true;
 }
 // Stable routing; retains histories and per-lane smoother state.
 // Live LFO knob (public 177+16*lfo+knob): knob 0 rate,2 symmetry,5 morph,6 phase,8 amplitude,9 fade-in. lfoBase is
 // reapplied every block; morph/symmetry retarget their 0x2ddee0 smoothers; phase is used at the next retrigger.
 // knob 1 time division (<=20), 3 sync, 4 mono (global lane), 7 form (factory forms need prepared waves).
 bool setLfoKnob(int lfo,int knob,float value){if(!valid||lfo<0||lfo>3||!lfoEnabled[lfo]||!std::isfinite(value)||value<0||value>1)return false;LfoSettings&b=lfoBase[lfo];
  switch(knob){case 0:b.rate=value;break;case 2:b.symmetry=value;lfoSymmetryS_[lfo].setTarget(value);break;case 5:b.morph=value;lfoMorphS_[lfo].setTarget(value);break;case 6:b.phase=value;break;case 8:b.amplitude=value;break;case 9:b.fadeIn=value;break;case 1:{int d=int(value*999.98999f);if(d>20)return false;b.timeDivision=d;break;}case 3:b.sync=int(value*1.99f)!=0;break;case 4:b.global=int(value*1.99f)!=0;break;
   case 7:{int form=std::min(51,int(value*999.98999f));if(form>=5){int wave=form-3,p=wave==2?48:wave-1,n=wave==48?2:wave+1;const HarmonicWave*w[3]={waves_.get(p),waves_.get(wave),waves_.get(n)};
     if(!w[0]||!w[1]||!w[2])return false; // factory forms need their waves prepared off RT (prepareAllWaves for editing)
     for(int v=0;v<17;v++)lfos[v][lfo].bindFactoryWaves(w[0],w[1],w[2]);}b.form=form;break;}default:return false;}return true;}
 // Editing mode, off RT: every wave and the primary bank, so wave/LFO form edits never need RT preparation (~12.8 MB).
 bool prepareAllWaves(){if(!valid||callbackStarted_)return false;for(int id=0;id<49;id++)if(!waves_.prepare(id))return false;return waves_.preparePrimary();}
 // Live envelope knob (public 113+16*env+knob, knob 0..5 = attack,decay,sustain,slope time,slope level,release).
 bool setEnvelopeKnob(int env,int knob,float value){if(!valid||env<0||env>3||knob<0||knob>9||!std::isfinite(value)||value<0||value>1)return false;
  EnvelopeSettings s=envSettings[env];float*f[6]={&s.attack,&s.decay,&s.sustain,&s.slopeTime,&s.slopeLevel,&s.release};int*c[4]={&s.attackCurve,&s.decayCurve,&s.slopeCurve,&s.releaseCurve};if(knob<6)*f[knob]=value;else *c[knob-6]=int(value*2.99f);
  if(!(polyMode?poly.setEnvelopeSettings(env,s):mono.setEnvelopeSettings(env,s)))return false;envSettings[env]=s;return true;}
 // Shared FX knob edit (see SharedPostChain::setEffectParameter); requires the shared post chain.
 bool setEffectParameter(int id,float value){return valid&&post_&&(id>=12&&id<=20?post_->setEqualizerParameter(id,value):post_->setEffectParameter(id,value));}
 // Master volume (public 9): smoothed per lane like balance; no voice/filter/envelope reset.
 bool setVolume(float volume){
  if(!valid||!std::isfinite(volume)||volume<0||volume>1)return false;
  if(post_&&!post_->setVolume(volume))return false;
  for(int v=0;v<17;v++)if(!voices[v].setVolume(volume))return false;
  return true;
 }
 bool setFilterBalance(float balance){
  if(!valid||!std::isfinite(balance)||balance<0||balance>1)return false;
  for(int v=0;v<17;v++)if(!voices[v].setFilterBalance(balance))return false;
  return true;
 }
 // Stable filter model/routing only: update smoothed base cutoff/resonance, retaining filter history.
 bool setFilterChoice(int index,int type,int mode){if(!valid||index<0||index>1)return false;for(int v=0;v<17;v++)if(!voices[v].setFilterChoice(index,type,mode))return false;return true;}
 bool setFilterKeytrack(float v){if(!valid)return false;for(int i=0;i<17;i++)if(!voices[i].setFilterKeytrack(v))return false;return true;}
 bool setFilterLink(bool on){if(!valid)return false;for(int i=0;i<17;i++)if(!voices[i].setFilterLink(on))return false;return true;}
 bool setFilterRouting(int route){if(!valid)return false;for(int i=0;i<17;i++)if(!voices[i].setFilterRouting(route))return false;return true;}
 bool setOscillatorKey(int index,bool follow){if(!valid)return false;for(int i=0;i<17;i++)if(!voices[i].setOscillatorKey(index,follow))return false;return true;}
 bool setOscillatorPhase(int index,float knob){if(!valid)return false;for(int i=0;i<17;i++)if(!voices[i].setOscillatorPhase(index,knob))return false;return true;}
 // Glide log switch (public 4): shape of the next glide events in both routers.
 bool setGlideShape(int shape){if(!valid||shape<0||shape>999)return false;const bool m=mono.setGlideShape(shape),q=poly.setGlideShape(shape);if(!(polyMode?q:m))return false;cfgShape_=shape;return true;} // an unconfigured router ignores it
 bool setOscillatorInvert(int index,bool inverted){if(!valid||index<0||index>=4)return false;for(int v=0;v<17;v++)if(!voices[v].setOscillatorInvert(index,inverted))return false;return true;}
 // Output switches on the shared chain: Boost 712, EQ power 11, Warm 711, Soft 713.
 bool setOutputSwitch(int id,bool on){return valid&&post_&&post_->setOutputSwitch(id,on);}
 bool setFilterControls(int index,float cutoff,float resonance){
  if(!valid||index<0||index>1||!std::isfinite(cutoff)||!std::isfinite(resonance)||cutoff<0||cutoff>1||resonance<0||resonance>1)return false;
  for(int v=0;v<17;v++)if(!voices[v].setFilter(index,cutoff,resonance))return false;
  return true;
 }
 // Serialized mixer edit; stable enabled oscillator graph and resource bindings.
 bool setOscillatorMixer(int index,float mix,float pan,float send){
  if(!valid||index<0||index>=4)return false;
  for(float value:{mix,pan,send})if(!std::isfinite(value)||value<0||value>1)return false;
  for(int v=0;v<17;v++)if(!voices[v].setMixer(index,mix,pan,send))return false;
  return true;
 }
 // Serialized base-knob edit between callbacks; preserves oscillator phase and smoother state.
 bool setOscillatorShape(int index,float ctrlA,float ctrlB){
  if(!valid||index<0||index>=4||!std::isfinite(ctrlA)||!std::isfinite(ctrlB)||ctrlA<0||ctrlA>1||ctrlB<0||ctrlB>1)return false;
  for(int v=0;v<17;v++)if(!voices[v].setShape(index,ctrlA,ctrlB))return false;
  return true;
 }
 // Serialized control update between render callbacks.
 bool setMacroTarget(int index,float value){
  if(!valid||index<0||index>=4||!std::isfinite(value)||value<0||value>1)return false;
  macros_.setTarget(index,value);return true;
 }
 // Serialized preset initialization only; live wheel automation uses another lifecycle.
 bool setStoredWheel(int i,float v){return valid&&controllers.setStoredWheel(i,v);}
 bool prepareStoredWheels(float wheel,float mod){return valid&&!callbackStarted_&&!queuedNoteOns_&&controllers.prepareStoredWheels(wheel,mod);}
 // Pitch-bend range from the public knobs (measured: min(int(knob*999.98999),36) semitones; bend_up for
 // positive wheel, bend_dn for negative); OSC pitch += wheel*range (work/general/pitch_bend).
 static float bendRange(float knob){int c=int(knob*999.98999f);return float(c<0?0:c>36?36:c);}
 // Native2ed072/2ed3bc: coarse choice128.99001, fine +/- .99 semitones.
 bool setGlobalTuning(float shift,float fine){if(!valid||!std::isfinite(shift)||!std::isfinite(fine)||shift<0||shift>1||fine<0||fine>1)return false;
  float coarse=float(int(shift*128.99001f)-64),cents=fine*1.98f+-.99f;tuning_=(coarse+cents)*(1.f/127.f);if(shift!=shiftKnob_||fine!=fineKnob_){mono.wakeMidi();poly.wakeMidi();}shiftKnob_=shift;fineKnob_=fine;return true;}
 // Serialized preparation, off the audio thread; degree0 and final period are included.
 bool prepareMicroTuning(const float*degrees,int count,float root=69,int reference=4){
  if(!valid||callbackStarted_||queuedNoteOns_||!microTuning_.prepare(degrees,count,root,reference))return false;
  microTuningPrepared_=true;return setGlobalTuning(shiftKnob_,fineKnob_);
 }
 bool setBendRange(float upKnob,float downKnob){if(!std::isfinite(upKnob)||!std::isfinite(downKnob)||upKnob<0||upKnob>1||downKnob<0||downKnob>1)return false;bendUp=bendRange(upKnob);bendDown=bendRange(downKnob);return true;}
 // Import preset MIDI controls before the first callback. The legacy schema
 // predates saved tuning and wheel values.
 bool prepareGlobalMidi(const float* parameters,int count){
  if(!parameters||(count!=714&&count!=parameter::parameter_count))return false;
  const bool extended=count==parameter::parameter_count;
  const float up=parameters[parameter::bend_up],down=parameters[parameter::bend_dn];
  const float shift=extended?parameters[parameter::pitch_shift]:.5f;
  const float fine=extended?parameters[parameter::pitch_fine]:.5f;
  const float wheel=extended?parameters[parameter::bend_wheel]:.5f;
  const float mod=extended?parameters[parameter::mod_wheel]:0.f;
  for(float value:{up,down,shift,fine,wheel,mod})
   if(!std::isfinite(value)||value<0||value>1)return false;
  return prepareStoredWheels(wheel,mod)&&setBendRange(up,down)&&setGlobalTuning(shift,fine);
 }
 // Live Stepper knobs (public stp1/2 rate, time): the running clock keeps its position; increments follow the new value.
 bool setStepperKnob(int id,float v){if(!valid||!std::isfinite(v)||v<0||v>1)return false;using namespace parameter;
  const int i=(id==stp1_rate||id==stp1_time)?0:(id==stp2_rate||id==stp2_time)?1:-1;if(i<0)return false;auto&st=steppers_[i];
  if(id==stp1_time||id==stp2_time){const int d=int(v*999.98999f);if(d<0||d>20)return false;}
  st.raw[id-(i?stp2_start1:stp1_start1)]=v;if(!st.prepared)return true;
  if(id==stp1_rate||id==stp2_rate)st.rate=v;else{const int d=int(v*999.98999f);if(d<0||d>20)return false;st.division=d;st.time=v;}
  st.increment=StepperClock::increment(st.mode,st.rate,st.division,st.bpm,sr);return true;}
 // Live Stepper pattern and switch edits (measured, live_generic stepper_data/stepper_probe): Start/CrvX/CrvY/Repeat/Hold
 // rebuild that step's curve at once from the stored values; End is only stored (Native rebuilds on the step's next other
 // edit, which then uses the new End). Mode, first/last step, Mono, Retrigger and Loop act on the running clocks.
 bool setStepperParameter(int id,float v){using namespace parameter;
  if(!valid||!std::isfinite(v)||v<0||v>1||id<stp1_start1||id>stp2_hold16)return false;
  const int i=id>=stp2_start1?1:0,k=id-(i?stp2_start1:stp1_start1);auto&st=steppers_[i];
  if(k==80||k==81)return setStepperKnob(id,v);
  const int e=int(v*999.98999f);
  if((k==82&&e>2)||((k==83||k==84)&&e>15))return false;
  st.raw[k]=v;if(!st.prepared||(k>=16&&k<32))return true;
  if(k<80||k>=88){const int j=k<80?k%16:k-88;
   return st.curves[j].prepare(st.raw[j],st.raw[16+j],st.raw[32+j],st.raw[48+j],int(st.raw[64+j]*3.99f)+1,st.raw[88+j]>=.5f);}
  switch(k){
   case 82:st.mode=e;st.increment=StepperClock::increment(e,st.rate,st.division,st.bpm,sr);break;
   case 83:st.first=e;break;
   case 84:st.last=e;break;
   case 85:st.global=v>=.5f;break;
   case 86:st.retrigger=v>=.5f;break;
   case 87:st.loop=v>=.5f;break;}
  st.hostAligned=st.mode==2&&!st.retrigger;return true;}
 bool setStepperTempo(float bpm){
  if(!valid||!std::isfinite(bpm)||bpm<1||bpm>1000)return false;
  for(auto& stepper:steppers_)if(stepper.prepared&&stepper.mode!=0){
   stepper.bpm=bpm;
   stepper.increment=StepperClock::increment(stepper.mode,0,stepper.division,bpm,sr);
  }
  return true;
 }
 // The host supplies the quarter-note position at the beginning of the next block.
 bool setStepperHostPosition(double ppq){
  if(!valid||!std::isfinite(ppq)||std::abs(ppq)>1000000)return false;
  stepperPpq_=float(ppq);return true;
 }
 // Prepare steppers used by this matrix.
 bool prepareSteppers(const float* p,int count,float bpm){
  using namespace parameter;
  if(!valid||callbackStarted_)return false;
  PreparedMatrix routes;
  if(!routes.compile(p,count))return false;
  StepperSource prepared[2];
  for(int i=0;i<2;i++){
   const int offset=i*(stp2_start1-stp1_start1);
   if(count>stp1_hold16+offset)for(int k=0;k<104;k++)prepared[i].raw[k]=std::isfinite(p[stp1_start1+offset+k])?p[stp1_start1+offset+k]:0.f;
   // Unrouted Steppers are prepared too (live routing) and do not run until a route reads them.
   const bool routed=routes.sourceUsage(22+i)||routes.count(222+i);
   if(count<=stp1_hold16+offset){if(routed)return false;continue;}
   if(![&]{
   auto value=[&](int id){return p[id+offset];};
   auto enumeration=[&](int id){
    float v=value(id);
    return std::isfinite(v)&&v>=0&&v<=1?int(v*999.98999f):-1;
   };
   auto& stepper=prepared[i];
   const int mode=enumeration(stp1_mode),division=enumeration(stp1_time);
   stepper.first=enumeration(stp1_start);stepper.last=enumeration(stp1_stop);
   if(mode<0||mode>2||division<0||division>20||stepper.first<0||
      stepper.last>15||stepper.first>stepper.last||!std::isfinite(value(stp1_mono))||
      !std::isfinite(value(stp1_rtrg))||!std::isfinite(value(stp1_loop)))return false;
   stepper.retrigger=value(stp1_rtrg)>=.5f;
   stepper.loop=value(stp1_loop)>=.5f;
   stepper.hostAligned=mode==2&&!stepper.retrigger;
   stepper.division=division;stepper.mode=mode;stepper.bpm=bpm;
   stepper.time=value(stp1_time);
   const float rate=value(stp1_rate);
   if(!std::isfinite(rate)||rate<0||rate>1||!std::isfinite(bpm)||bpm<=0)return false;
   stepper.global=value(stp1_mono)>=.5f;
   stepper.rate=rate;
   stepper.increment=StepperClock::increment(mode,rate,division,bpm,sr);
   for(int j=0;j<16;j++){
    const float repeat=value(stp1_repeat1+j);
    if(!std::isfinite(repeat)||repeat<0||repeat>1||!stepper.curves[j].prepare(
      value(stp1_start1+j),value(stp1_end1+j),value(stp1_crvX1+j),value(stp1_crvY1+j),
      int(repeat*3.99f)+1,value(stp1_hold1+j)>=.5f))return false;
   }
   return true;}()){if(routed)return false;float keep[104];std::copy(prepared[i].raw,prepared[i].raw+104,keep);prepared[i]=StepperSource{};std::copy(keep,keep+104,prepared[i].raw);continue;}
   prepared[i].prepared=true;
  }
  for(int i=0;i<2;i++)steppers_[i]=prepared[i];
  return true;
 }
 // Host tempo change between audio blocks; existing note countdowns retain their durations.
 // Live Arp knobs (public 651 length, 652 speed, 653 swing). Length/swing feed the per-block gate controls.
 bool setArpeggiatorKnob(int id,float v){if(!valid||!arpPrepared_||!std::isfinite(v)||v<0||v>1)return false;
  if(id==parameter::arp_length){arpLength_=v;return true;}if(id==parameter::arp_swing){arpSwing_=v;return true;}
  if(id==parameter::arp_speed)return arp_.setDivision(std::min(20,int(v*999.98999f)));return false;}
 // Live Arp pattern/switch edits (measured, live_generic arp_data): step Pitch/Velocity are stored only (Native keeps
 // the decoded pattern), Hold, Wrap, Velocity mode, Octave and Mode act on the running scheduler.
 // Arp On/Off (measured): takes effect after the current block's MIDI. Off stops the generated notes; held keys do
 // not sound until pressed again. On drops the block's direct notes and releases direct Poly voices (Mono keeps its note
 // until the Arp's first note); the Arp starts from keys pressed afterwards. Applied at the start of the next render.
 bool arpRawLoaded_=false,arpShadow_=false,arpShadowRunning_=false,arpShadowLiveRoute_=false;float arpRaw_[56]{};bool arpPrepared_=false,directHeld_[128]{},blockNoteOn_[128]{};int cfgVoiceCount_=1;unsigned pressOrder_[128]{},pressCounter_=0;int arpTogglePending_=-1;
 void applyArpToggle(){
  if(arpTogglePending_<0)return;const bool on=arpTogglePending_==1;arpTogglePending_=-1;if(on==arpEnabled_)return;
  if(!on){arp_.stop([&](int n,int vel,int packed){if(polyMode)poly.enqueueArp(n,vel,packed,0);else mono.enqueueArp(n,vel,packed,0);});
   arpHeldCount_=0;arpInputCount_=0;arpVelocity_.fill(0);arpDeferred_.fill(false);arpPedal_=false;arpEnabled_=false;return;}
  // Poly, all voices held by keys and a note-on in this block: in Native that note steals the oldest key's voice before the
  // switch, but the voice keeps its pitch and is no longer reachable by that key (measured: oldest held key keeps sounding,
  // its note-off goes to the Arp). Modelled: the oldest held key is not released; the block's note events are dropped.
  /* The shadow arpeggiator (Arp Off) does not carry keys into Arp On: start as before, empty and stopped. */
  arp_.stop([](int,int,int){});arpHeldCount_=0;arpInputCount_=0;arpVelocity_.fill(0);arpDeferred_.fill(false);arpShadowRunning_=false;
  int keepKey=-1;
  if(polyMode){int held=0;unsigned oldest=~0u;bool stealOn=false;for(int k=0;k<128;k++)if(directHeld_[k]&&!blockNoteOn_[k]){held++;if(pressOrder_[k]<oldest){oldest=pressOrder_[k];keepKey=k;}}
   for(int k=0;k<128;k++)stealOn=stealOn||(blockNoteOn_[k]&&directHeld_[k]);if(!(stealOn&&held>=cfgVoiceCount_))keepKey=-1;
   const int dropped=poly.discardQueuedNotes();queuedNoteOns_-=std::min(queuedNoteOns_,dropped);}
  // Mono: with a note-on in this block the mono voice was taken before the switch and sounds on; otherwise held keys are released.
  bool monoKeep=false;if(!polyMode){for(int k=0;k<128;k++)monoKeep=monoKeep||(blockNoteOn_[k]&&directHeld_[k]);const int dropped=mono.discardQueuedNotes();queuedNoteOns_-=std::min(queuedNoteOns_,dropped);}
  if(!polyMode&&!monoKeep){int keys[128],n=0;for(int k=0;k<128;k++)if(directHeld_[k]&&!blockNoteOn_[k])keys[n++]=k;
   std::sort(keys,keys+n,[&](int a,int b){return pressOrder_[a]>pressOrder_[b];}); // prepend newest first -> queue releases in press order
   for(int i=0;i<n;i++)mono.prependNoteOff(keys[i]);}
  for(int k=0;k<128;k++){if(directHeld_[k]&&!blockNoteOn_[k]&&polyMode&&k!=keepKey)poly.insertNoteOffAfterFirstOn(k);directHeld_[k]=false;} // Mono: the direct note sounds on until the Arp's first note; Poly: a kept stealing note plays on
  arpEnabled_=true;arpChord_=int(arpRaw_[parameter::arp_mode-parameter::arp_on]*999.98999f)>=9;mono.prepareArpChord(arpChord_&&!polyMode);}
 bool setArpeggiatorParameter(int id,float v){using namespace parameter;
  if(!valid||!std::isfinite(v)||v<0||v>1||id<arp_on||id>arp_note16)return false;
  if(id==arp_length||id==arp_speed||id==arp_swing){arpRaw_[id-arp_on]=v;if(!arpPrepared_)return true;return setArpeggiatorKnob(id,v);}
  const int e=int(v*999.98999f);arpRaw_[id-arp_on]=v;
  if(id==arp_on){if(!arpPrepared_)return v<=.5f;arpTogglePending_=v>.5f?1:0;return true;}
  if(!arpPrepared_||(id>=arp_vel1&&id<=arp_vel16)||(id>=arp_note1&&id<=arp_note16))return true;
  if(id>=arp_hold1&&id<=arp_hold16){arp_.setStepHold(id-arp_hold1,v>.5f);return true;}
  if(id==arp_wrap)return arp_.setLastStep(std::min(15,e));
  if(id==arp_velocity)return arp_.setVelocityMode(std::min(3,e));
  if(id==arp_octave)return arp_.setMaxOctave(std::min(3,e));
  if(id==arp_mode){if(!arp_.setSelector(std::min(9,e)))return false;if(arpEnabled_&&arpChord_!=(e>=9))arpChord_=e>=9;return true;}
  return false;}
 bool setArpeggiatorTempo(float bpm){return valid&&(!arpEnabled_||arp_.setTempo(bpm));}
 // Prepare the measured Step mode before rendering or queuing notes.
 bool prepareArpeggiator(const float* p,int count,float bpm){
  using namespace parameter;
  if(!valid||!p||count<=arp_on||callbackStarted_||queuedNoteOns_||arpInputCount_)return false;
  if(!std::isfinite(p[arp_on]))return false;
  const bool off=p[arp_on]<=.5f;arpEnabled_=false;arpPrepared_=false;
  if(count<=arp_note16)return off;
  for(int k=0;k<56;k++)arpRaw_[k]=std::isfinite(p[arp_on+k])?p[arp_on+k]:0.f;
  auto enumeration=[&](int id){
   const float value=p[id];
   return std::isfinite(value)&&value>=0&&value<=1?int(value*999.98999f):-1;
  };
  const int mode=enumeration(arp_mode);
  if(mode<0)return off;
  std::array<ArpStepPattern,16> pattern;
  for(int i=0;i<16;i++){
   const float hold=p[arp_hold1+i];
   if(!std::isfinite(hold)||!pattern[i].decode(p[arp_note1+i],p[arp_vel1+i]))return off;
   pattern[i].hold=hold>.5f;
  }
  arpLength_=p[arp_length];arpSwing_=p[arp_swing];
  arpRawLoaded_=true;
  // Native clamps Speed above division 20 to 20 (measured 21/25/30/40/999 == 20, 2026-11-15) and Wrap above 15 to 15
  // (measured 16/17/30 == 15 over 131072 frames, 2026-11-15).
  // Velocity mode above 3 plays as 3 (stage 8: factory ARP The Guitarp HJ, mode 4 == 3 at 3.6e-5).
  // Configured also when Off, so a live Arp On needs no preparation on the audio thread.
  arpPrepared_=arp_.configure(bpm,std::min(20,enumeration(arp_speed)),arpSwing_,arpLength_,
                             std::min(15,enumeration(arp_wrap)),std::min(3,enumeration(arp_velocity)),pattern,sr,std::min(3,enumeration(arp_octave)),polyMode,std::min(9,mode));
  if(off)return true;
  arpEnabled_=arpPrepared_;
  arpChord_=mode>=9;
  mono.prepareArpChord(arpChord_&&!polyMode);
  return arpEnabled_;
 }
 // Notes, sustain CC64 (router) and the seven controller sources (PitchWheel, ModWheel, Aftertouch,
 // CC2/4/11/64) are accepted; other messages return false.
 // Release component of preset loading only; parameter/resource/FX installation separate.
 // Preset load that keeps the voice family (mono 0..3 or poly 4/5): mode and polyphony switch at the block boundary,
 // voices already sounding finish with their state (Native, PRESET_VOICE_MODE_2026-11-15.md). Mono<->Poly is refused.
 bool setVoicing(int voiceMode,int voiceCount){if(!valid||voiceMode<0||voiceMode>5||(voiceMode>=4)!=polyMode)return false;arp_.setVoiceMode(voiceMode);
  if(polyMode){if(!poly.setVoicing(voiceMode,voiceCount))return false;for(int v=0;v<17;v++)voices[v].setPolyManyVoices(voiceCount!=1);return true;}
  return mono.setMode(voiceMode);}
 // Mono<->Poly at a preset load. prepareVoiceFamily() runs off RT and configures the other router; switchVoiceFamily()
 // at the block boundary hands new notes to it while the old router finishes its release on its own voices
 // for the preset-release block (Native, PRESET_VOICE_MODE_2026-11-15.md): voices 0..15 poly, voice 16 mono during that block.
 // Scope: per-voice matrix routes only (no global targets >=110, no global-lane sources), no Arp, LFO, macros or steppers
 // (their shared lanes are not split yet) - refused otherwise.
 bool voiceFamilySwitchAllowed()const{if(!valid||arpEnabled_||(matrixBound&&usesMacros(matrix))||drain_)return false;if(matrixBound){for(int t=110;t<230;t++)if(matrix.count(t))return false;for(int src=0;src<32;src++)if(matrix.sourceUsage(src)==2)return false;}for(int i=0;i<4;i++)if(lfoEnabled[i]&&(!matrixBound||matrix.sourceUsage(8+i)))return false;for(int i=0;i<2;i++)if(steppers_[i].prepared&&(!matrixBound||matrix.sourceUsage(22+i)||matrix.count(222+i)))return false;return true;}
 // Editor-side form of voiceFamilySwitchAllowed() from the public values alone (no runtime state is read, so it may run
 // beside the audio thread); the audio thread re-checks the runtime state in switchVoiceFamily().
 static bool voiceFamilySwitchAllowedFor(const float*p,int count){if(!p||(count!=714&&count!=725)||p[parameter::arp_on]>.5f)return false;
  PreparedMatrix m;if(!m.compile(p,count))return false;if(usesMacros(m))return false;for(int t=110;t<230;t++)if(m.count(t))return false;for(int src=0;src<32;src++)if(m.sourceUsage(src)==2)return false;
  LfoControlMapping lfo;if(!decodeLfoControls(p,count,lfo,120))return false;for(int i=0;i<4;i++)if(lfo.enabled[i]&&m.sourceUsage(8+i))return false;
  for(int i=0;i<2;i++)if(m.sourceUsage(22+i)||m.count(222+i))return false;return true;}
 // checkRuntime=false: the caller checked voiceFamilySwitchAllowedFor() on its own values (editor beside the audio thread).
 bool prepareVoiceFamily(int voiceMode,int voiceCount,bool checkRuntime=true){if((checkRuntime&&!voiceFamilySwitchAllowed())||!valid||voiceMode<0||voiceMode>5||(voiceMode>=4)==polyMode)return false;
  bool ok=voiceMode>=4?poly.configure(voiceMode,voiceCount,cfgGlide_,cfgShape_,cfgAnti_,envSettings,cfgUses_,sr):mono.configure(voiceMode,cfgGlide_,cfgShape_,cfgAnti_,envSettings,sr,cfgUses_);
  if(!ok)return false;if(voiceMode>=4)poly.setDrift(drift_);else mono.setDrift(drift_);familyPrepared_=true;familyMode_=voiceMode;familyCount_=voiceCount;return true;}
 // Live Anticlick (public 722): every holder of the flag (routers, MIDI velocity smoothing, source readers) takes the new
 // value; it acts from the next trigger / transition (Native: the change shows at the next note-on).
 int pendingMonoAnti_=-1; // Mono note policy reads Anticlick when the block's MIDI is delivered: applied after this block
 bool setAntiClick(bool a){if(!valid)return false;cfgAnti_=a;if(!poly.setAntiClick(a)&&polyMode)return false;pendingMonoAnti_=a?1:0;for(int v=0;v<17;v++)voices[v].setAntiClick(a);return true;}
 bool isPolyMode()const{return polyMode;}
 // Native source startup: the first callback after a cold load must carry no note-on (render refuses it otherwise).
 bool startupCallbackPending()const{return startupCallback_&&!callbackStarted_;}
 // Live Voice mode / Poly count (public 0,1): within a family as setVoicing; Mono<->Poly only when the editor prepared that
 // family off RT (prepareVoiceFamily with the same mode and count), then the preset-load switch; otherwise refused.
 bool liveDrain_=false,liveAdoptPending_=false;
 bool setVoiceModeLive(int voiceMode,int voiceCount){if(!valid||voiceMode<0||voiceMode>5)return false;if((voiceMode>=4)==polyMode)return setVoicing(voiceMode,voiceCount);arp_.setVoiceMode(voiceMode);
  if(!familyPrepared_||familyMode_!=voiceMode||(voiceMode>=4&&familyCount_!=voiceCount))return false;const bool toMono=polyMode;if(!switchVoiceFamily())return false;
  if(toMono){if(!poly.requestLiveRelease())return false;liveAdoptPending_=true;liveDrain_=true;}return true;}
 bool switchVoiceFamily(){if(!familyPrepared_||!voiceFamilySwitchAllowed())return false;familyPrepared_=false;if(polyMode)liveAdoptPending_=true;drain_=polyMode?2:1;polyMode=!polyMode;if(!polyMode&&!mono.seedPitch(poly.previousPitch()))return false; // Native: mono glide starts at the last poly pitch
  // Voice 16 changes owner (poly global lane <-> mono voice): its activity history belongs to the old owner.
 if(!polyMode)wasActive[16]=false;else for(int v=0;v<16;v++)wasActive[v]=false;
 
  for(int v=0;v<17;v++)voices[v].setPolyManyVoices(polyMode&&familyCount_!=1);return true;}
 bool releaseNotesForPreset(int frames){if(!valid||arpEnabled_||queuedNoteOns_||presetReleasePending_||frames<1||frames>256)return false;bool ok=polyMode?poly.requestPresetRelease(frames):mono.requestPresetRelease(frames);if(ok){presetReleasePending_=true;presetReleaseFrames_=frames;}return ok;}
 bool releaseNotesForPreset256(){return releaseNotesForPreset(256);}
 // Borrowed ENV buffers, valid until next render. Mono has only lane16.
 const float* envelopeBuffer(int voice,int env)const{return voice<0||voice>16||env<0||env>3?nullptr:polyMode?poly.envelope(voice,env):voice==16?mono.envelope(env):nullptr;}
 bool enqueue(int status,int note,int velocity,int frame){if(!valid||presetReleasePending_)return false;
  if(!arpEnabled_&&arpPrepared_&&(status==0x80||status==0x90)&&note>=0&&note<128&&velocity>=0&&velocity<128&&frame>=0&&frame<256&&arpInputCount_<256&&!(arpInputCount_&&frame<arpInput_[arpInputCount_-1].frame))
   arpInput_[arpInputCount_++]={note,status==0x90?velocity:0,frame}; /* shadow arpeggiator keys (Arp Off) */
  if(arpEnabled_&&(status==0x80||status==0x90)){
   if(note<0||note>127||velocity<0||velocity>127||frame<0||frame>255||
      arpInputCount_==256||(arpInputCount_&&frame<arpInput_[arpInputCount_-1].frame))return false;
   arpInput_[arpInputCount_++]={note,status==0x90?velocity:0,frame};
   if(status==0x90&&velocity>0)++queuedNoteOns_;
   return true;
  }
  if(arpEnabled_&&status==0xB0&&note==64){
   if(frame<0||frame>255||arpInputCount_==256||
      (arpInputCount_&&frame<arpInput_[arpInputCount_-1].frame)||
      !controllers.enqueue(status,note,velocity,frame))return false;
   arpInput_[arpInputCount_++]={arpPedalEvent,velocity,frame};
   return true;
  }
  if(status==0xE0||status==0xD0||status==0xB0){bool source=controllers.enqueue(status,note,velocity,frame);bool pedal=status==0xB0&&note==64&&(polyMode?poly.enqueue(status,note,velocity,frame):mono.enqueue(status,note,velocity,frame));return source||pedal;}
  bool accepted=polyMode?poly.enqueue(status,note,velocity,frame):mono.enqueue(status,note,velocity,frame);if(accepted&&status==0x90&&velocity>0)queuedNoteOns_++;if(accepted&&(status==0x80||status==0x90)&&note>=0&&note<128){directHeld_[note]=status==0x90&&velocity>0;if(status==0x90&&velocity>0){blockNoteOn_[note]=true;pressOrder_[note]=++pressCounter_;}}return accepted;}
 // parameters: current public values for a due recompilation (may be nullptr when none is pending).
 bool render(float*stereo,int frames,float monotonicSeconds,const float*parameters=nullptr,int parameterCount=0){
  if(!valid||(requirePost_&&!post_)||!stereo||frames<1||frames>256||(presetReleasePending_&&frames!=presetReleaseFrames_)||(startupCallback_&&queuedNoteOns_))return false;presetReleasePending_=false;ScopedRealtimeFloatingPoint floatingPoint;const bool firstCallback=!callbackStarted_;callbackStarted_=true;
  if(refresh.beginCallback()&&parameters){PreparedMatrix check;if(!check.compile(parameters,parameterCount)||!matrixAllowed(check)){valid=false;for(int i=0;i<2*frames;i++)stereo[i]=0;return false;}matrixBound=matrix.compile(parameters,parameterCount);bindMatrixEverywhere();}
  applyArpToggle();
  if(arpEnabled_&&!renderArp(frames))return false;
  /* Arp Off: Native keeps a shadow arpeggiator for ArpStep (Src 25). Unrouted it is frozen (stopped, lane 0);
     routed, it runs (restart rule at the key handling in renderArp). */
  if(!arpEnabled_&&arpPrepared_){const bool routed=matrixBound&&matrix.sourceUsage(24);
   if(routed&&!arpShadowRunning_)arpShadowLiveRoute_=!firstCallback;
   bool rendered=false;if(routed||arpInputCount_){arpShadow_=true;const bool ok=renderArp(frames);arpShadow_=false;if(!ok)return false;rendered=true;}
   if(routed)arpShadowRunning_=true;else{arpShadowLiveRoute_=false;if(arpShadowRunning_||rendered){arp_.stop([](int,int,int){});arp_.clearSource();arpShadowRunning_=false;}}}
  if(!controllers.render(frames))return false;const float*wheel=controllers.buffer(16);
  // Original constructs NoteOn metadata using the previous cached glide step,
  // then evaluates current scalar glide before MIDI processing. ENV/LFO/MIDI/OSC
  // and Stepper buffers here are from the previous callback; controllers and ArpStep are current.
  float nextGlide=-1;if(matrixBound&&matrix.count(221)){MatrixSources src;if(!(polyMode?poly.bindSources(16,src,frames):mono.bindSources(src,frames)))return false;src.frames=frames;controllers.bind(src);if(macrosEnabled_)macros_.bind(src);for(int i=0;i<2;i++)if(matrix.sourceUsage(22+i))src.channel[22+i]=steppers_[i].buffers[16];if(arpEnabled_)src.channel[24]=arpStepBuffer_;for(int i=0;i<4;i++){src.channel[i]=voices[16].oscillatorSource(i);if(lfoEnabled[i])src.channel[source::lfo1-1+i]=lfoBuffers[16][i];}
   bindLfoProvenance(src,16,true);float depthSamples[32]{};
   if(frames>=2)for(int i=0;i<32;i++)if(src.channel[i])depthSamples[i]=src.channel[i][frames-2];
   // Without Arp, nested Stepper values latch while the shared lane is idle.
   // Main routes still read the live previous-block buffer.
   for(int i=0;i<2;i++){
    if(frames>=2&&(arpEnabled_||(priorSharedGate_&&(!polyMode||steppers_[i].global))))glideStepperDepth_[i]=depthSamples[22+i];
    depthSamples[22+i]=glideStepperDepth_[i];
   }
   if(!evaluateModulationScalar(glideBase_,matrix_curve_type[221],matrix.routes(221),matrix.count(221),src,nextGlide,false,frames>=2?depthSamples:nullptr))return false;
   glideControl_=nextGlide;}
  else if(glideEdited_){nextGlide=glideBase_;glideControl_=nextGlide;}
  for(int v=0;v<17;v++){voiceExternal[v]=MatrixSources{};if(macrosEnabled_&&macroVisibleBeforeVoice(v))bindVisibleMacros(v,voiceExternal[v]);if(polyMode&&v<16&&!macroPublished_[v])voiceExternal[v].absentDepthSources|=uint32_t(15)<<25;controllers.bind(voiceExternal[v]);for(int i=0;i<4;i++)voiceExternal[v].channel[i]=voices[v].oscillatorSource(i);for(int i=0;i<4;i++)if(lfoEnabled[i])voiceExternal[v].channel[source::lfo1-1+i]=lfoBuffers[polyMode&&lfoBase[i].global?16:v][i];bindLfoProvenance(voiceExternal[v],v);voiceExternalPtr[v]=&voiceExternal[v];} // LFO: previous block (computed after ENV)
  if(arpEnabled_||arpPrepared_)for(auto& source:voiceExternal)source.channel[24]=arpStepBuffer_;
  bool envelopeRoutes=false;
  if(matrixBound)for(int target=50;target<=79;target++)
   if((target-50)%8<6)envelopeRoutes|=matrix.count(target)>0;
  // Stepper rates consume the preceding ENV block. Render before the routers
  // overwrite those buffers, including when ENV is only a nested depth source.
  bool stepperReadsEnvelope=false;
  if(matrixBound)for(int target=222;target<=223;target++)
   for(int i=0;i<matrix.count(target);i++){
    const auto& route=matrix.routes(target)[i];
    auto isEnvelope=[](int source){return source>=4&&source<=7;};
    stepperReadsEnvelope|=isEnvelope(route.source);
    for(int d=0;d<route.depthCount;d++)
     stepperReadsEnvelope|=isEnvelope(route.depth[d].source1)||isEnvelope(route.depth[d].source2);
   }
  const bool earlySteppers=(envelopeRoutes||stepperReadsEnvelope)&&
                           (matrix.sourceUsage(22)||matrix.sourceUsage(23));
  auto afterMonoMidi=[&](bool active){
   if(!earlySteppers)return true;
   if(!mono.bindSources(voiceExternal[16]))return false;
   bool gates[17]{};
   gates[16]=active;
   return renderSteppers(frames,16,gates);
  };
  auto afterPolyMidi=[&](const bool* active){
   if(!earlySteppers)return true;
   for(int v=0;v<17;v++)if(!poly.bindSources(v,voiceExternal[v]))return false;
   return renderSteppers(frames,0,active);
  };
  const float transpose=tuning_;
  const float fine=microTuningPrepared_?microTuning_.referenceFine():0;
  const MicroTuning*scale=microTuningPrepared_&&microTuning_.enabled()?&microTuning_:nullptr;
  if(!(polyMode?poly.renderWithMidiCallback(frames,monotonicSeconds,nullptr,voiceExternalPtr,wheel,bendUp*(1.f/127.f),bendDown*(1.f/127.f),transpose,nextGlide,afterPolyMidi,fine,scale):mono.renderWithMidiCallback(frames,monotonicSeconds,nullptr,&voiceExternal[16],wheel,bendUp*(1.f/127.f),bendDown*(1.f/127.f),transpose,nextGlide,afterMonoMidi,fine,scale)))return false;
  if(drain_&&!(drain_==2?poly.renderWithMidiCallback(frames,monotonicSeconds,nullptr,voiceExternalPtr,wheel,bendUp*(1.f/127.f),bendDown*(1.f/127.f),transpose,nextGlide,afterPolyMidi,fine,scale):mono.renderWithMidiCallback(frames,monotonicSeconds,nullptr,&voiceExternal[16],wheel,bendUp*(1.f/127.f),bendDown*(1.f/127.f),transpose,nextGlide,afterMonoMidi,fine,scale)))return false;
  // Native cfg+1e0 is the final raw-NoteOn clock interval for this callback.
  // Caller supplies monotonic seconds; batched NoteOns leave the recent interval.
  /* Free-phase note clock. With the Arp On the voices hear only the Arp's generated note-ons, so those (not the keys)
     and source-waking silent starts drive the fresh-phase gap (stage 8: factory SQ Bite, ARP The Guitarp HJ, FX Unharmonic under the controlled clock). */
  {const int ons=arpEnabled_?arpGeneratedOns_:queuedNoteOns_;if(ons){phaseElapsed_=ons>1?0.f:std::max(0.f,monotonicSeconds-lastNoteClock_);lastNoteClock_=monotonicSeconds;}queuedNoteOns_=0;arpGeneratedOns_=0;}
  for(int i=0;i<2*frames;i++)stereo[i]=0;
  // Native scheduling is by LFO node, then by voice. Local nodes visit0..15
  // before their optional global lane16; global nodes visit only16. Complete
  // every LFO node before oscillator rendering, retaining shared-pool order.
  bool gates[17]{};int first=(polyMode||drain_)?0:16;
  for(int v=first;v<17;v++){
   const bool pv=isPolyVoice(v);bool active=pv?poly.envelopeActive(v):mono.envelopeActive();
   /* Stage 8: a note started and released inside this block (ENV1 Release 0, idle again at block end) still renders it
      (Native: on 13/off 14..200, same block, exact incl. tail; factory SQ One And One). */
   // A silent Chord/held-selector start renders one source block even with idle ENV1; expiry does not.
   bool onset=pv?poly.silentSourceWake(v):mono.silentSourceWake();for(int f=0;f<frames&&!onset;f++)onset=(pv?poly.frame(v,f):mono.frame(f)).trigger[1]==1&&(pv||mono.frame(f).packedTrigger!=6);
   gates[v]=active||wasActive[v]||onset;wasActive[v]=active;
   auto&src=voiceExternal[v];src=MatrixSources{};if(macrosEnabled_&&macroVisibleBeforeVoice(v))bindVisibleMacros(v,src);if(polyMode&&v<16&&!macroPublished_[v])src.absentDepthSources|=uint32_t(15)<<25;if(!(pv?poly.bindSources(v,src):mono.bindSources(src)))return false;controllers.bind(src);for(int i=0;i<4;i++)src.channel[i]=voices[v].oscillatorSource(i);
   for(int i=0;i<4;i++)if(lfoEnabled[i])src.channel[source::lfo1-1+i]=lfoBuffers[polyMode&&lfoBase[i].global?16:v][i];bindLfoProvenance(src,v);
  }
  priorSharedGate_=gates[16];
  if(matrixBound&&matrix.sourceUsage(24))
   for(int v=first;v<17;v++)voiceExternal[v].channel[24]=arpStepBuffer_;
  if(earlySteppers){
   for(int i=0;i<2;i++)if(matrix.sourceUsage(22+i))
    for(int v=first;v<17;v++)voiceExternal[v].channel[22+i]=steppers_[i].buffers[(steppers_[i].global||arpEnabled_)?16:v];
  }else if(!renderSteppers(frames,first,gates))return false;
  for(int i=0;i<4;i++)if(lfoEnabled[i]){
   // An LFO no route reads does not run (measured: a live route to it continues from its frozen state).
   if(matrixBound&&!matrix.sourceUsage(8+i))continue;
   // Shared node controls advance once per callback, including idle lanes.
   const float*baseMorph=lfoMorphS_[i].process(frames,sr),*baseSymmetry=lfoSymmetryS_[i].process(frames,sr);
   bool requiredGlobal=matrixBound&&matrix.sourceUsage(8+i)==2;
   auto renderLane=[&](int v){
    if(!gates[v]&&!(v==16&&requiredGlobal))return true;
    // Native LFO storage clears max(old,new) on resize and post-processes padded SIMD lanes.
    int&previousFrames=lfoBufferFrames_[v][i];if(previousFrames!=frames){int clear=(std::max(previousFrames,frames)+3)&~3;for(int f=0;f<clear;f++){lfoBuffers[v][i][f]=0;lfoExceptional_[v][i][f]=false;}}previousFrames=frames;
    const MidiControlFrame*control=polyMode?&poly.frame(v,0):&mono.frame(0);auto&src=voiceExternal[v];
    const float*morph=baseMorph,*sym=baseSymmetry;phaseRouted[i]=false;LfoSettings m=lfoBase[i];
    if(matrixBound){int t=82+7*i;auto scalar=[&](int target,float&knob){int n=matrix.count(target);float out;if(n&&evaluateModulationScalar(knob,matrix_curve_type[target],matrix.routes(target),n,src,out))knob=out;};
     if(m.sync){float local=0,global=0;scalar(t,local);scalar(229,global);m.timeDivision=std::min(20,m.timeDivision+int(local*20.f+float(int(global*20.f))));}else{scalar(229,m.rate);scalar(t,m.rate);}scalar(t+4,m.amplitude);float start=Lfo::fixedPhase(m.phase);int pn=matrix.count(t+2);if(pn){float out;if(evaluateModulationScalar(start,matrix_curve_type[t+2],matrix.routes(t+2),pn,src,out))start=out;phaseStart[i]=start;phaseRouted[i]=true;}
     auto vec=[&](int target,const float*base,float*out)->const float*{int n=matrix.count(target);if(!n)return base;auto padded=src;padded.frames=(frames+3)&~3;return evaluateModulationVectorPrepared(base,out,scratch,512,matrix_curve_type[target],matrix.routes(target),n,padded,true)?out:nullptr;};
     sym=vec(t+1,baseSymmetry,lfoScratch[0]);morph=vec(t+3,baseMorph,lfoScratch[1]);if(!sym||!morph)return false;}if(!lfos[v][i].configure(m,sr))return false;
    lfoHasExceptional_[v][i]=false;bool retrigger=false;for(int f=0;f<frames;f++)retrigger=retrigger||control[f].trigger[1]==1;lfos[v][i].beginBlock(retrigger);
    // Factory-wave LFOs latch Morph at block start; built-ins consume its vector.
    for(int f=0;f<frames;f++){if(control[f].trigger[1]==1){float start=phaseRouted[i]?phaseStart[i]:Lfo::fixedPhase(lfoBase[i].phase);bool fresh=polyMode?poly.freshAttack(v):mono.freshAttack();if(!lfos[v][i].noteOnOwned(start,fresh,monotonicSeconds,lfoPools[i],false))return false;}lfos[v][i].setMorphSymmetry(morph[m.form>=5?0:f],sym[f]);lfoExceptional_[v][i][f]=lfos[v][i].exceptionalNextOutput();lfoHasExceptional_[v][i]|=lfoExceptional_[v][i][f];lfoBuffers[v][i][f]=lfos[v][i].process();}
    for(int f=frames;f<((frames+3)&~3);f++)lfoBuffers[v][i][f]=((lfoBuffers[v][i][f]-1.f)+sym[f])*m.amplitude;
    return true;
   };
   if(polyMode&&!lfoBase[i].global){for(int v=0;v<16;v++)if(!renderLane(v))return false;if(requiredGlobal&&!renderLane(16))return false;}
   else if(!renderLane(16))return false;
   // Later LFO nodes read the same newly published values and provenance.
   for(int v=first;v<17;v++)bindLfoProvenance(voiceExternal[v],v);
  }
  // Macros no route reads do not run (measured: a live route to a Macro starts from its frozen smoother).
  if(macrosEnabled_&&matrixBound&&usesMacros(matrix)){
   auto global=voiceExternal[16];global.frames=frames;
   if(polyMode){
    if(!macros_.advance(frames,sr))return false;
    for(int v=0;v<16;v++)if(gates[v]){
     auto local=voiceExternal[v];local.frames=frames;
     if(!macros_.evaluate(matrix,local,macroPublished_[v]))return false;
     macroPublished_[v]=true;
    }
    if(!macros_.evaluate(matrix,global))return false;
   }else if(!macros_.process(matrix,global,sr,firstCallback||gates[16]))return false;
   for(int v=first;v<17;v++)if(v==16||gates[v]){macros_.bind(voiceExternal[v]);voiceExternal[v].absentDepthSources&=~(uint32_t(15)<<25);macroPublished_[v]=true;}
  }
  unsigned processedSources[17]{};int last=(polyMode&&!drain_)?15:16;
  for(int v=first;v<=last;v++)if(gates[v]){const bool pv=isPolyVoice(v);
   const MidiControlFrame*control=pv?&poly.frame(v,0):&mono.frame(0);const float*env=pv?poly.envelope(v,0):mono.envelope(0);
   VoiceRenderState owner{gates[v],pv?poly.freshAttack(v):mono.freshAttack(),pv?poly.attackOrigin(v):mono.attackOrigin()};
   if(!voices[v].renderControlled(scratch,frames,control,env,lookup,&voiceExternal[v],phaseElapsed_,&owner))return false;
   processedSources[v]=15;for(int f=0;f<2*frames;f++)stereo[f]+=scratch[f];
  }
  // Native renders the preset-release block with the old router, then its voices stop (measured Mono->Poly exact).
  // Poly->Mono: Native keeps one voice sounding after that block (open, PRESET_VOICE_MODE_2026-11-15.md).
  if(pendingMonoAnti_>=0){mono.setAntiClick(pendingMonoAnti_==1);pendingMonoAnti_=-1;}
  // Live Poly->Mono (setVoiceModeLive): the old Poly voices render the switch block, are released after it and keep
  // rendering until their ENV1 is idle.
  // Live Poly->Mono, after the switch block (measured, LIVE_MISC_2026-11-15.md): the mono voice takes over the newest poly
  // voice (its envelopes and pitch; the sound continues on voice 16's graph); the other old poly voices stop, as at a preset load.
  if(liveAdoptPending_){liveAdoptPending_=false;const int v=poly.lastOnsetVoice();
   if(v>=0&&v<16&&poly.envelopeActive(v)){Envelope e4[4];for(int i=0;i<4;i++){e4[i]=poly.envelopeAt(v,i);const float o=poly.liveAttackOrigin(i);if(o>=0)e4[i].adoptAttackOrigin(o);else if(o==-1.f)e4[i].adoptReleaseFromAttack();}
    mono.adoptEnvelopes(e4);mono.seedPitch(poly.midiAt(v).currentPitch());poly.silenceVoice(v);}
   else mono.seedPitch(poly.previousPitch());
   for(bool&h:directHeld_)h=false;liveDrain_=false;}
  if(!liveDrain_&&drain_)drain_=0;
  // The cold mono chord lane can reach its first attack without resetting
  // oscillator phase. Prime its sources during the explicit warm callback.
  // Only after a leading rest (measured 2026-11-10); a sounding first step starts like Step mode
  // (stage 8: native Chord with one key == Step, factory SQ One And One / SQ Dust Swing V).
  const bool primeMonoChord=arpEnabled_&&arpChord_&&!polyMode&&startupCallback_&&!gates[16]&&arp_.leadingChordRest();
  if(primeMonoChord||(matrixBound&&(polyMode||(startupCallback_&&!gates[16])))){
   unsigned required=primeMonoChord?15:0;for(int i=0;i<4;i++)if(matrix.sourceUsage(i)==2)required|=1u<<i;
   if(required){VoiceRenderState owner{true,polyMode?poly.freshAttack(16):mono.freshAttack(),polyMode?poly.attackOrigin(16):mono.attackOrigin(),required};if(!voices[16].renderControlled(scratch,frames,polyMode?&poly.frame(16,0):&mono.frame(0),polyMode?poly.envelope(16,0):mono.envelope(0),lookup,&voiceExternal[16],phaseElapsed_,&owner))return false;processedSources[16]|=required;}
  }
  // Base filter knobs belong to shared nodes; dormant voice slots must follow their timebase.
  for(int v=0;v<17;v++)if(processedSources[v]!=15){voices[v].advanceFilterSmoothers(frames);voices[v].advanceMixerSmoothers(frames);}
  if(nativeSourceStartup_)for(int v=0;v<17;v++)voices[v].advanceSourceSmoothers(frames,15^processedSources[v]);startupCallback_=false;
  if(post_){for(int i=0;i<frames;i++){postL_[i]=stereo[2*i];postR_[i]=stereo[2*i+1];}const float*volume=nullptr;const float*editedVolume=post_->volumeEdited()?post_->smoothedVolume(frames):nullptr;if(editedVolume&&!(matrixBound&&matrix.count(145)))volume=editedVolume;if(matrixBound&&matrix.count(145)){auto src=voiceExternal[16];src.frames=frames;
   // Shared volume sees the global lane for main routes, but local poly
   // steppers are absent from nested depth unless Arp shares their lanes.
   uint32_t absentDepthSources=0;
   if(polyMode&&!arpEnabled_)for(int i=0;i<2;i++)
    if(!steppers_[i].global)absentDepthSources|=uint32_t(1)<<(22+i);
   for(int i=0;i<4;i++)src.channel[i]=voices[16].oscillatorSource(i);for(int f=0;f<frames;f++)lfoScratch[2][f]=editedVolume?editedVolume[f]:post_->baseVolume();if(!evaluateModulationVectorPrepared(lfoScratch[2],lfoScratch[1],scratch,512,matrix_curve_type[145],matrix.routes(145),matrix.count(145),src,true,absentDepthSources))return false;volume=lfoScratch[1];}const float*eqControls[9]{};bool hasEq=false;if(matrixBound){auto src=voiceExternal[16];src.frames=frames;for(int i=0;i<4;i++)src.channel[i]=voices[16].oscillatorSource(i);const auto&base=post_->baseEqualizer();for(int k=0;k<9;k++)if(matrix.count(146+k)){float value=k%3==0?base.frequency[k/3]:k%3==1?base.q[k/3]:base.gain[k/3];for(int f=0;f<frames;f++)lfoScratch[2][f]=value;if(!evaluateModulationVectorPrepared(lfoScratch[2],postEq_[k],scratch,512,matrix_curve_type[146+k],matrix.routes(146+k),matrix.count(146+k),src,true))return false;eqControls[k]=postEq_[k];hasEq=true;}}auto postSources=voiceExternal[16];postSources.frames=frames;for(int i=0;i<4;i++)postSources.channel[i]=voices[16].oscillatorSource(i);SharedPostModulation postContext{matrixBound?&matrix:nullptr,&postSources};if(!post_->process(postL_,postR_,frames,volume,hasEq?eqControls:nullptr,&postContext))return false;for(int i=0;i<frames;i++){stereo[2*i]=postL_[i];stereo[2*i+1]=postR_[i];}}
  for(bool&b:blockNoteOn_)b=false;
  return true;}
 VoiceGraph&voice(int v){return voices[v<0?0:v>16?16:v];}
 float waveOffset(int voice,int osc)const{return voice>=0&&voice<17?voices[voice].waveOffset(osc):0;}
 int requestedWave(int voice,int osc)const{return voice>=0&&voice<17?voices[voice].requestedWave(osc):-1;}
 bool postPhaserControlState(int k,float&value,float&target,float&cutoff,int&state)const{return post_&&post_->phaserControlState(k,value,target,cutoff,state);}
 float postPhaserPhase()const{return post_?post_->phaserPhase():0;}
 float glideControl()const{return glideControl_;}
 const MidiControlFrame*control(int v)const{return polyMode?&poly.frame(v<0?0:v>16?16:v,0):&mono.frame(0);}
 VoiceAllocationState allocationState(int voice)const{return polyMode?poly.allocationState(voice):VoiceAllocationState{};}
 const PitchLookup&pitchLookup()const{return lookup;}
 float lfoValue(int v,int i,int frame)const{return v>=0&&v<17&&i>=0&&i<4&&frame>=0&&frame<256?lfoBuffers[v][i][frame]:0;}
 double lfoPhase(int v,int i)const{return v>=0&&v<17&&i>=0&&i<4?lfos[v][i].phase():0;}
};
}




// ---- envelope_parameter_binding.h ----


namespace spirebridge {
// Decode all envelope knobs and native static source-use requirements off RT.
inline bool decodeEnvelopeControls(const float*p,int count,EnvelopeSettings*out,int*uses){
 PreparedMatrix matrix;if(!out||!uses||!matrix.compile(p,count))return false;
 for(int e=0;e<4;e++){int b=113+16*e;auto&s=out[e];s.attack=p[b];s.decay=p[b+1];s.sustain=p[b+2];s.slopeTime=p[b+3];s.slopeLevel=p[b+4];s.release=p[b+5];s.attackCurve=int(p[b+6]*2.99f);s.decayCurve=int(p[b+7]*2.99f);s.slopeCurve=int(p[b+8]*2.99f);s.releaseCurve=int(p[b+9]*2.99f);uses[e]=matrix.sourceUsage(4+e);}
 return true;
}
}




#include <memory>
#include <string>
#include <vector>
namespace spirebridge {
struct EngineSetupOptions {
 float sampleRate=48000;
 float bpm=120;
 // Native plugin start: post-chain control smoothers and source smoothers as after instantiation (measured, preset_install).
 bool nativeStartup=true;
 // Editing: every wave prepared (prepareAllWaves) and the editable WT-mix path, so live edits never need an allocation.
 bool editable=true;
};
// Why a preset cannot be played: the setup stage and, when known, the public parameter id with its reason.
struct SetupStatus {
 bool ok=false;
 std::string stage;
 int parameter=-1;
 std::string reason;
 std::string text()const{if(ok)return "supported";std::string s=stage;if(parameter>=0)s+=" (parameter "+std::to_string(parameter)+")";if(!reason.empty())s+=": "+reason;return s;}
};
inline bool setupFail(SetupStatus&st,const char*stage,int parameter=-1,const char*reason=""){st.ok=false;st.stage=stage;st.parameter=parameter;st.reason=reason?reason:"";return false;}
inline bool supportedParameterCount(int count){return count==714||count==725;}
// Which route makes the oscillator stage refuse a preset: each matrix slot target and inline ENV/LFO target is switched
// off in turn; the first one whose removal lets the stage decode is named. Off the audio thread (decodes repeatedly).
inline std::string explainRouteRefusal(const float*p,int count,bool nativeStartup){
 auto ok=[&](const float*q){GraphControlMapping m;return decodeGraphControls(q,count,m,true,nativeStartup);};
 auto choice=[](float v){return int(v*999.98999f);};
 auto src=[&](int id){return id>=0&&id<schema::modulation_source_count&&*schema::modulation_sources[id]?std::string(schema::modulation_sources[id]):"source "+std::to_string(id);};
 auto trg=[&](int id){return id>=0&&id<schema::modulation_target_count&&*schema::modulation_targets[id]?std::string(schema::modulation_targets[id]):"target "+std::to_string(id);};
 float q[725];
 for(int s=0;s<15;s++){const int b=288+10*s;for(int j=0;j<4;j++){const int t=b+3+2*j;if(t>=count||choice(p[t])==0)continue;for(int i=0;i<725;i++)q[i]=i<count?p[i]:0.f;q[t]=0;
  if(ok(q)){const int a=choice(p[b]),c=choice(p[b+1]);std::string from=src(a);if(c)from+=" x "+src(c);return "matrix slot "+std::to_string(s+1)+" route "+std::to_string(j+1)+": "+from+" -> "+trg(choice(p[t]))+" (public ids "+std::to_string(b)+"/"+std::to_string(t)+")";}}}
 static const char*owner[8]={"ENV1","ENV2","ENV3","ENV4","LFO1","LFO2","LFO3","LFO4"};
 for(int k=0;k<8;k++)for(int j=0;j<2;j++){const int t=123+16*k+3*j;if(t>=count||choice(p[t])==0)continue;for(int i=0;i<725;i++)q[i]=i<count?p[i]:0.f;q[t]=0;
  if(ok(q))return std::string(owner[k])+" target "+std::to_string(j+1)+" -> "+trg(choice(p[t]))+" (public id "+std::to_string(t)+")";}
 // Several routes: every route that alone (all other targets off) still makes the stage refuse.
 std::vector<int> targets;for(int s=0;s<15;s++)for(int j=0;j<4;j++){const int t=288+10*s+3+2*j;if(t<count&&choice(p[t]))targets.push_back(t);}
 for(int k=0;k<8;k++)for(int j=0;j<2;j++){const int t=123+16*k+3*j;if(t<count&&choice(p[t]))targets.push_back(t);}
 for(int i=0;i<725;i++)q[i]=i<count?p[i]:0.f;for(int t:targets)q[t]=0;if(!ok(q))return "";
 std::string list;int named=0;
 for(int t:targets){for(int i=0;i<725;i++)q[i]=i<count?p[i]:0.f;for(int u:targets)if(u!=t)q[u]=0;if(ok(q))continue;
  std::string what;if(t>=288){const int s=(t-288)/10,b=288+10*s;what="matrix slot "+std::to_string(s+1)+": "+src(choice(p[b]))+" -> "+trg(choice(p[t]));}else{const int k=(t-123)/16;what=std::string(owner[k])+" -> "+trg(choice(p[t]));}
  list+=(named?"; ":"")+what+" (public id "+std::to_string(t)+")";named++;}
 return named?list:"a combination of routes";}
// Builds and fully prepares an engine. On failure returns nullptr and fills status.
inline std::unique_ptr<VoiceEngine> buildEngine(const float*p,int count,const EngineSetupOptions&o,SetupStatus&st){
 st=SetupStatus{};
 if(!p){setupFail(st,"parameters missing");return nullptr;}
 if(!supportedParameterCount(count)){setupFail(st,"parameter schema",-1,count==442||count==711?"legacy schema without verified defaults for the missing parameters":"unknown parameter count");st.reason+=" ("+std::to_string(count)+" values)";return nullptr;}
 for(int i=0;i<count;i++)if(!std::isfinite(p[i])||p[i]<0||p[i]>1){setupFail(st,"parameter value",i,"outside the normalized range [0,1] or not finite");return nullptr;}
 // Legacy 714 input: the newer public values read past the given count stay zero, exactly as in the validated renderers.
 float full[725]{};for(int i=0;i<count;i++)full[i]=p[i];p=full;
 GraphControlMapping mapping;
 if(!decodeGraphControls(p,count,mapping,true,o.nativeStartup)){setupFail(st,"oscillators/filters/mixer",mapping.rejectedParameter,mapping.reason);
  if(mapping.rejectedParameter<0){const std::string route=explainRouteRefusal(p,count,o.nativeStartup);if(!route.empty())st.reason+=" - "+route;}return nullptr;}
 EnvelopeSettings env[4];int uses[4];
 if(!decodeEnvelopeControls(p,count,env,uses)){setupFail(st,"envelopes");return nullptr;}
 for(int i=0;i<4;i++)mapping.settings.oscillators[i].phase=mapping.sourcePhase[i];
 auto engine=std::make_unique<VoiceEngine>();
 if(!engine->configure(mapping.settings,int(p[0]*999.98999f),int(p[1]*999.98999f)+1,p[5],int(p[4]*999.98999f),p[722]>=.5f,env,uses,o.sampleRate,o.editable)){setupFail(st,"voice engine (mode, polyphony, glide, sample rate or oscillator family)");return nullptr;}
 if(o.editable&&!engine->prepareAllWaves()){setupFail(st,"wave preparation for editing");return nullptr;}
 if(!engine->prepareArpeggiator(p,count,o.bpm)){setupFail(st,"arpeggiator");return nullptr;}
 for(int i=0;i<4;i++)if(!engine->setMacroTarget(i,count>714+i?p[714+i]:0.f)){setupFail(st,"macros",714+i);return nullptr;}
 if(!engine->prepareGlobalMidi(p,count)){setupFail(st,"global MIDI (bend range, tuning, wheels)");return nullptr;}
 PostChainStart post;post.nativeControlStartup=o.nativeStartup;
 if(!engine->prepareSharedPostChain(p,count,o.bpm,post)){setupFail(st,"effects chain (shaper, phaser, chorus, delay, reverb, EQ, compressor)");return nullptr;}
 if(o.nativeStartup&&!engine->prepareNativeSourceStartup()){setupFail(st,"source startup state");return nullptr;}
 LfoControlMapping lfo;
 if(!decodeLfoControls(p,count,lfo,o.bpm)){setupFail(st,"LFOs");return nullptr;}
 const LfoSettings*enabled[4]{};for(int i=0;i<4;i++)if(lfo.enabled[i])enabled[i]=&lfo.settings[i];
 if(!engine->prepareSteppers(p,count,o.bpm)){setupFail(st,"steppers");return nullptr;}
 if(!engine->configureLfos(enabled)){setupFail(st,"LFO configuration");return nullptr;}
 if(!engine->loadMatrix(p,count)){PreparedMatrix check;const bool compiled=check.compile(p,count);setupFail(st,"modulation matrix",compiled?-1:check.rejectedParameter(),compiled?"routes compile but use a source or target the engine does not support":check.reason());return nullptr;}
 st.ok=true;st.stage="ready";return engine;
}
}



// ---- parameter_control.h ----

// ---- spsc_queue.h ----

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <type_traits>
namespace spirebridge {
// Exactly one producer and one consumer. Reset/destruction require both quiescent.
// One slot is reserved; failed push never overwrites or blocks.
template<class T,std::size_t Capacity> class SpscQueue {
 static_assert(Capacity>=2&&(Capacity&(Capacity-1))==0,"power-of-two capacity required");
 static_assert(Capacity<=0x80000000u,"index capacity");
 static_assert(std::is_trivially_copyable<T>::value,"queue payload must be trivial");
 static_assert(std::atomic<std::uint32_t>::is_always_lock_free,"lock-free32-bit atomics required");
 struct alignas(64) Cursor {std::atomic<std::uint32_t> value{0};};
 std::array<T,Capacity> data_{};Cursor write_,read_;
 public:
 static constexpr std::size_t capacity=Capacity-1;
 bool push(const T&value)noexcept{auto w=write_.value.load(std::memory_order_relaxed);auto next=(w+1)&(Capacity-1);if(next==read_.value.load(std::memory_order_acquire))return false;data_[w]=value;write_.value.store(std::uint32_t(next),std::memory_order_release);return true;}
 bool pop(T&value)noexcept{auto r=read_.value.load(std::memory_order_relaxed);if(r==write_.value.load(std::memory_order_acquire))return false;value=data_[r];read_.value.store(std::uint32_t((r+1)&(Capacity-1)),std::memory_order_release);return true;}
 void reset()noexcept{write_.value.store(0,std::memory_order_relaxed);read_.value.store(0,std::memory_order_relaxed);}
 SpscQueue()=default;SpscQueue(const SpscQueue&)=delete;SpscQueue&operator=(const SpscQueue&)=delete;
};
}




#include <cmath>
namespace spirebridge {
// A normalized edit, not a resource/model transaction. Extend supported() only with
// a state-preserving backend setter and evidence. Unsupported IDs never enter queue.
class ParameterControl {
 struct Change {std::uint16_t id=0;float value=0;};
 SpscQueue<Change,256> queue_;std::array<float,parameter::parameter_count> current_{};bool prepared_=false;int count_=0;
 public:
 enum class Enqueue {Queued,NotPrepared,Invalid,Unsupported,Full};
 struct Applied {unsigned applied=0,rejected=0;};
 static constexpr unsigned maxPerBlock=32;
 static constexpr bool unisonId(int id)noexcept{
  for(int i=0;i<4;i++)if(id==parameter::osc1_udet+19*i||id==parameter::osc1_uden+19*i||id==parameter::osc1_uwid+19*i)return true;
  return false;
 }
 static constexpr bool tuningId(int id)noexcept{
  for(int i=0;i<4;i++)if(id>=parameter::osc1_oct+19*i&&id<=parameter::osc1_fine+19*i)return true;
  return false;
 }
 static constexpr bool mixerId(int id)noexcept{
  if(id>=parameter::mix_osc1&&id<=parameter::mix_osc4)return true;
  for(int i=0;i<4;i++)if(id==parameter::osc1_pan+19*i||id==parameter::osc1_mixto+19*i)return true;
  return false;
 }
 static constexpr bool effectId(int id)noexcept{return id==7||(id>=12&&id<=20)||(id>=241&&id<=249)||(id>=250&&id<=256)||id==258||id==259||(id>=260&&id<=266)||(id>=267&&id<=272)||(id>=273&&id<=278)||id==281||(id>=279&&id<=287)||(id>=706&&id<=710);}
 static constexpr bool lfoId(int id)noexcept{if(id<177||id>240)return false;int k=(id-177)%16;return k<=9;}
 static constexpr bool envelopeId(int id)noexcept{return id>=113&&id<=170&&(id-113)%16<10;}
 // Route depth/velocity (inline ENV/LFO 124,125,127,128+16k; matrix slot Amt1..4). Applied by Native's
 // deferred ten-callback matrix rebuild: the host must pass parameters()/parameterCount() to render.
 // Route topology (sources/targets of slots and inline ENV/LFO targets): rebuilt by the deferred matrix refresh.
 static constexpr bool sourceModelId(int id)noexcept{if(id<25||id>25+57+12)return false;int k=(id-25)%19;return k==0||k==11||k==12;}
 static constexpr bool analogId(int id)noexcept{return id>=40&&id<=97&&(id-40)%19==0;}
 static constexpr bool routeTopologyId(int id)noexcept{
  if(id>=123&&id<=240){int o=(id-123)%16;return o==0||o==3;}
  if(id>=288&&id<=437){int o=(id-288)%10;return o==0||o==1||o==3||o==5||o==7||o==9;}
  return false;}
 static constexpr bool routeAmountId(int id)noexcept{
  if(id>=123&&id<=240){int o=(id-123)%16;return o==1||o==2||o==4||o==5;}
  if(id>=288&&id<=437){int o=(id-288)%10;return o==2||o==4||o==6||o==8;}
  return false;}
 const float*parameters()const noexcept{return current_.data();}
 // Consumer side: a value the owner applied outside the queue (preset-change voicing / source model switch).
 void assumeApplied(int id,float v)noexcept{if(id>=0&&id<parameter::parameter_count&&std::isfinite(v)&&v>=0&&v<=1)current_[id]=v;}
 int parameterCount()const noexcept{return count_;}
 static constexpr bool supported(int id)noexcept{
  if(id==parameter::anticlick||id==parameter::mode||id==parameter::poly||id==parameter::bend_wheel||id==parameter::mod_wheel||id==parameter::eq_band||id==parameter::phs_pre||id==parameter::osc_all_pt||id==parameter::lfo_all_rt||sourceModelId(id)||analogId(id)||routeTopologyId(id)||(id>=parameter::arp_on&&id<=parameter::arp_note16)||(id>=parameter::stp1_start1&&id<=parameter::stp2_hold16)||id==parameter::drift||id==parameter::stp1_rate||id==parameter::stp1_time||id==parameter::stp2_rate||id==parameter::stp2_time||id==parameter::arp_length||id==parameter::arp_speed||id==parameter::arp_swing||(id>=parameter::osc1_mute&&id<=parameter::osc1_mute+3)||id==parameter::warm||id==parameter::soft||id==parameter::flt_keytrack||id==parameter::flt_link||id==parameter::flt_rout||id==parameter::glide_log||id==parameter::pitch_shift||id==parameter::pitch_fine||(id>=parameter::osc1_key&&id<=parameter::osc1_key+57&&(id-parameter::osc1_key)%19==0)||(id>=parameter::osc1_phase&&id<=parameter::osc1_phase+57&&(id-parameter::osc1_phase)%19==0)||id==parameter::boost||id==parameter::eq_power||id==parameter::flt1_type||id==parameter::flt1_mode||id==parameter::flt2_type||id==parameter::flt2_mode||(id>=parameter::osc1_inv&&id<=parameter::osc1_inv+57&&(id-parameter::osc1_inv)%19==0)||id==parameter::velocity||id==parameter::glide||id==parameter::bend_up||id==parameter::bend_dn||routeAmountId(id)||unisonId(id)||tuningId(id)||mixerId(id)||id==parameter::flt_balance||id==parameter::volume||effectId(id)||envelopeId(id)||lfoId(id))return true;
  for(int i=0;i<4;i++)if(id==parameter::osc1_wave+19*i||id==parameter::osc1_wtmix+19*i||id==parameter::osc1_ctrlA+19*i||id==parameter::osc1_ctrlB+19*i)return true;
  return id==parameter::flt1_cut||id==parameter::flt1_res||id==parameter::flt2_cut||id==parameter::flt2_res||(id>=parameter::macro1&&id<=parameter::macro4);
 }
 // Off RT, before producer/consumer start (or after both stop); transactional validation.
 bool prepare(const float*p,int count)noexcept{
  if(!p||(count!=714&&count!=parameter::parameter_count))return false;
  for(int i=0;i<count;i++)if(!std::isfinite(p[i])||p[i]<0||p[i]>1)return false;
  current_.fill(0);for(int i=0;i<count;i++)current_[i]=p[i];count_=count;queue_.reset();prepared_=true;return true;
 }
 // Producer only. Full/unsupported are explicit; caller owns retry/coalescing policy.
 Enqueue enqueue(int id,float value)noexcept{
  if(!prepared_)return Enqueue::NotPrepared;
  if(id<0||id>=parameter::parameter_count||!std::isfinite(value)||value<0||value>1)return Enqueue::Invalid;
  if(!supported(id))return Enqueue::Unsupported;
  if(id>=parameter::osc1_wave&&(id-parameter::osc1_wave)%19==0&&id<=parameter::osc1_wave+57&&int(value*999.98999f)>48)return Enqueue::Invalid;
  return queue_.push(Change{std::uint16_t(id),value})?Enqueue::Queued:Enqueue::Full;
 }
 // Consumer only, at external host block boundary. Bounded even if producer is busy.
 // No MIDI/resource work, allocation, lock, or waiting. Engine must outlive this call.
 template<class Engine> Applied applyPending(Engine&engine,unsigned budget=maxPerBlock)noexcept{
  Applied result;if(!prepared_)return result;if(budget>maxPerBlock)budget=maxPerBlock;
  Change c;for(unsigned n=0;n<budget&&queue_.pop(c);n++){if(applyOne(engine,c))result.applied++;else result.rejected++;}
  return result;
 }
 // Consumer only: one change applied at once, without the queue (owner-driven preset change on the audio thread).
 template<class Engine> bool applyDirect(Engine&engine,int id,float value)noexcept{
  if(!prepared_||id<0||id>=parameter::parameter_count||!std::isfinite(value)||value<0||value>1||!supported(id))return false;
  if(id>=parameter::osc1_wave&&(id-parameter::osc1_wave)%19==0&&id<=parameter::osc1_wave+57&&int(value*999.98999f)>48)return false;
  return applyOne(engine,Change{std::uint16_t(id),value});
 }
 private:
 template<class Engine> bool applyOne(Engine&engine,const Change&c)noexcept{
   bool ok=false;
   if(c.id>=parameter::macro1&&c.id<=parameter::macro4)ok=engine.setMacroTarget(c.id-parameter::macro1,c.value);
   else if(c.id>=parameter::osc1_wave&&(c.id-parameter::osc1_wave)%19==0&&c.id<=parameter::osc1_wave+57)ok=engine.selectPreparedWave((c.id-parameter::osc1_wave)/19,int(c.value*999.98999f));
   else if(c.id>=parameter::osc1_wtmix&&(c.id-parameter::osc1_wtmix)%19==0&&c.id<=parameter::osc1_wtmix+57)ok=engine.setWaveMix((c.id-parameter::osc1_wtmix)/19,c.value);
   else if(unisonId(c.id)){int index=(c.id-parameter::osc1_udet)/19,detune=parameter::osc1_udet+19*index,density=parameter::osc1_uden+19*index,width=parameter::osc1_uwid+19*index;ok=engine.setUnisonControls(index,c.id==detune?c.value:current_[detune],c.id==density?c.value:current_[density],c.id==width?c.value:current_[width]);}
   else if(tuningId(c.id)){int index=(c.id-parameter::osc1_oct)/19,base=parameter::osc1_oct+19*index;ok=engine.setOscillatorTuning(index,c.id==base?c.value:current_[base],c.id==base+1?c.value:current_[base+1],c.id==base+2?c.value:current_[base+2]);}
   else if(c.id==parameter::flt_balance)ok=engine.setFilterBalance(c.value);
   else if(c.id==parameter::volume)ok=engine.setVolume(c.value);
   else if(c.id>=parameter::osc1_mute&&c.id<=parameter::osc1_mute+3){const int index=c.id-parameter::osc1_mute;const bool mute=int(c.value*1.99f)!=0;
    if(!engine.sourcePrepared(index))ok=mute||oscillatorLevel(current_[parameter::mix_osc1+index])==0||engine.enableDormantSource(index); /* unprepared: dormant enable when audible */
    else ok=engine.setOscillatorMute(index,mute);}
   else if(c.id>=parameter::stp1_start1&&c.id<=parameter::stp2_hold16)ok=engine.setStepperParameter(c.id,c.value);
   else if(c.id>=parameter::arp_on&&c.id<=parameter::arp_note16)ok=engine.setArpeggiatorParameter(c.id,c.value);
   else if(c.id==parameter::boost||c.id==parameter::eq_power||c.id==parameter::warm||c.id==parameter::soft)ok=engine.setOutputSwitch(c.id,int(c.value*1.99f)!=0);
   else if(c.id==parameter::flt_keytrack)ok=engine.setFilterKeytrack(c.value);
   else if(c.id==parameter::flt_link)ok=engine.setFilterLink(int(c.value*1.99f)!=0);
   else if(c.id==parameter::flt_rout)ok=engine.setFilterRouting(int(c.value*1.99f)!=0?1:0);
   else if(c.id==parameter::glide_log)ok=engine.setGlideShape(int(c.value*999.98999f));
   else if(c.id==parameter::pitch_shift||c.id==parameter::pitch_fine)ok=engine.setGlobalTuning(c.id==parameter::pitch_shift?c.value:current_[parameter::pitch_shift],c.id==parameter::pitch_fine?c.value:current_[parameter::pitch_fine]);
   else if(c.id>=parameter::osc1_key&&c.id<=parameter::osc1_key+57&&(c.id-parameter::osc1_key)%19==0)ok=engine.setOscillatorKey((c.id-parameter::osc1_key)/19,int(c.value*1.99f)!=0);
   else if(c.id>=parameter::osc1_phase&&c.id<=parameter::osc1_phase+57&&(c.id-parameter::osc1_phase)%19==0)ok=engine.setOscillatorPhase((c.id-parameter::osc1_phase)/19,c.value);
   else if(c.id==parameter::flt1_type||c.id==parameter::flt1_mode||c.id==parameter::flt2_type||c.id==parameter::flt2_mode){int index=c.id>=parameter::flt2_type?1:0,b=parameter::flt1_type+4*index;float t=c.id==b?c.value:current_[b],m=c.id==b+1?c.value:current_[b+1];ok=engine.setFilterChoice(index,int(t*999.98999f),int(m*999.98999f));}
   else if(c.id>=parameter::osc1_inv&&c.id<=parameter::osc1_inv+57&&(c.id-parameter::osc1_inv)%19==0)ok=engine.setOscillatorInvert((c.id-parameter::osc1_inv)/19,int(c.value*1.99f)!=0);
   else if(c.id==parameter::drift)ok=engine.setDrift(int(c.value*1.99f)!=0);
   else if(c.id==parameter::velocity)ok=engine.setVelocityResponse(c.value);
   else if(c.id==parameter::glide)ok=engine.setGlide(c.value);
   else if(c.id==parameter::bend_up||c.id==parameter::bend_dn)ok=engine.setBendRange(c.id==parameter::bend_up?c.value:current_[parameter::bend_up],c.id==parameter::bend_dn?c.value:current_[parameter::bend_dn]);
   else if(c.id==parameter::anticlick)ok=engine.setAntiClick(c.value>=.5f);
   else if(c.id==parameter::mode||c.id==parameter::poly){float m=c.id==parameter::mode?c.value:current_[parameter::mode],n=c.id==parameter::poly?c.value:current_[parameter::poly];ok=engine.setVoiceModeLive(int(m*999.98999f),int(n*999.98999f)+1);}
   else if(c.id==parameter::bend_wheel||c.id==parameter::mod_wheel)ok=engine.setStoredWheel(c.id-parameter::bend_wheel,c.value);
   // No audible effect in Native, static or live (measured, live_generic misc_data): stored only.
   else if(c.id==parameter::eq_band||c.id==parameter::phs_pre||c.id==parameter::osc_all_pt||c.id==parameter::lfo_all_rt)ok=true;
   else if(sourceModelId(c.id)){int index=(c.id-25)/19,b=25+19*index;auto pick=[&](int k){return c.id==b+k?c.value:current_[b+k];};
    /* A source silent at load has no model objects yet: the value is stored and used by its dormant preparation. */
    ok=!engine.sourcePrepared(index)||engine.switchSourceModel(index,int(pick(0)*999.98999f),int(pick(11)*999.98999f)+1,int(pick(12)*999.98999f));}
   else if(analogId(c.id))ok=engine.setOscillatorAnalog((c.id-40)/19,c.value);
   else if(routeTopologyId(c.id)){float old=current_[c.id];current_[c.id]=c.value;ok=engine.setRouteTopology(c.id,current_.data(),count_);if(!ok)current_[c.id]=old;}
   else if(routeAmountId(c.id)){float old=current_[c.id];current_[c.id]=c.value;ok=engine.setRouteAmount(c.id);if(!ok)current_[c.id]=old;}
   else if(effectId(c.id))ok=engine.setEffectParameter(c.id,c.value);
   else if(lfoId(c.id))ok=engine.setLfoKnob((c.id-177)/16,(c.id-177)%16,c.value);
   else if(envelopeId(c.id))ok=engine.setEnvelopeKnob((c.id-113)/16,(c.id-113)%16,c.value);
   else if(mixerId(c.id)){int index=c.id>=parameter::mix_osc1&&c.id<=parameter::mix_osc4?c.id-parameter::mix_osc1:(c.id-parameter::osc1_pan)/19;int mix=parameter::mix_osc1+index,pan=parameter::osc1_pan+19*index,send=parameter::osc1_mixto+19*index;ok=engine.setOscillatorMixer(index,c.id==mix?c.value:current_[mix],c.id==pan?c.value:current_[pan],c.id==send?c.value:current_[send]);
    /* A source silent at load sounds once its level is above zero and it is not muted: it needs the dormant preparation. */
    if(ok&&c.id==mix&&oscillatorLevel(c.value)>0&&int(current_[parameter::osc1_mute+index]*1.99f)==0&&!engine.sourcePrepared(index))ok=engine.enableDormantSource(index);}
   else if(c.id==parameter::flt1_cut||c.id==parameter::flt1_res||c.id==parameter::flt2_cut||c.id==parameter::flt2_res){int index=c.id>=parameter::flt2_cut?1:0,base=parameter::flt1_cut+4*index;float cut=c.id==base?c.value:current_[base],res=c.id==base+1?c.value:current_[base+1];ok=engine.setFilterControls(index,cut,res);}
   else{int index=(c.id-parameter::osc1_ctrlA)/19,base=parameter::osc1_ctrlA+19*index;float a=c.id==base?c.value:current_[base],b=c.id==base+1?c.value:current_[base+1];ok=engine.setOscillatorShape(index,a,b);}
   if(ok)current_[c.id]=c.value;return ok;
 }
};
}


#include <array>
#include <string>
namespace spirebridge {
struct EditResult {bool accepted=false;std::string reason;};
struct SwitchResult {bool ok=false;bool live=false;std::string reason;};
namespace session {
struct Switch {std::array<float,725> target{};int count=0;bool family=false;int mode=0,voices=1;bool voicing=false;unsigned alternateMask=0;};
inline int modeOf(const float*p){return int(p[0]*999.98999f);}
inline int voicesOf(const float*p){return int(p[1]*999.98999f)+1;}
inline bool decode(const float*p,int count,const EngineSetupOptions&o,GraphControlMapping&m){float full[725]{};for(int i=0;i<count&&i<725;i++)full[i]=p[i];return decodeGraphControls(full,count,m,true,o.nativeStartup);}
// shadow: the editor's view of the current values (every edit already queued included).
// concurrent: the audio thread runs beside the editor; runtime engine state is then not read (decisions from the values).
inline bool familyAllowed(VoiceEngine&e,const float*t,int count,bool concurrent){return concurrent?VoiceEngine::voiceFamilySwitchAllowedFor(t,count):true;}
inline bool prepareEdit(VoiceEngine&e,const float*shadow,int count,const EngineSetupOptions&o,int id,float v,std::string&why,bool concurrent=false){
 float t[725];for(int i=0;i<725;i++)t[i]=shadow[i];t[id]=v;
 if(id==0||id==1){const int m=modeOf(t),n=voicesOf(t);if((m>=4)!=e.isPolyMode()&&!(familyAllowed(e,t,count,concurrent)&&e.prepareVoiceFamily(m,n,!concurrent))){why="other voice family cannot be prepared (arpeggiator or routed use)";return false;}return true;}
 if(ParameterControl::sourceModelId(id)){const int oi=(id-25)/19;if(!e.sourcePrepared(oi))return true;GraphControlMapping tm;if(!decode(t,count,o,tm)){why=std::string("edited oscillator cannot be decoded: ")+tm.reason;return false;}
  auto osc=tm.settings.oscillators[oi];osc.phase=tm.sourcePhase[oi];if(!osc.enabled)return true;if(!e.prepareAlternateSource(oi,osc,o.editable)){why="oscillator model cannot be prepared";return false;}return true;}
 if((id>=21&&id<=24)||(id>=438&&id<=441)||(id>=25&&id<=100)){const int oi=id<=24?id-21:id>=438?id-438:(id-25)/19;
  if(!e.sourcePrepared(oi)){GraphControlMapping tm;if(!decode(t,count,o,tm)){why=std::string("edited oscillator cannot be decoded: ")+tm.reason;return false;}
   if(tm.settings.oscillators[oi].enabled){auto osc=tm.settings.oscillators[oi];osc.phase=tm.sourcePhase[oi];if(!e.prepareDormantSource(oi,osc,o.editable)){why="oscillator cannot be prepared";return false;}}}}
 return true;}
// current: the editor's view of the running preset; s.target/s.count filled by the caller.
inline bool prepareSwitch(VoiceEngine&e,const float*current,const EngineSetupOptions&o,Switch&s,std::string&why,bool concurrent=false){
 const float*t=s.target.data();s.mode=modeOf(t);s.voices=voicesOf(t);
 s.family=(s.mode>=4)!=e.isPolyMode();s.voicing=s.mode!=modeOf(current)||s.voices!=voicesOf(current);
 if(s.family&&!(familyAllowed(e,current,s.count,concurrent)&&e.prepareVoiceFamily(s.mode,s.voices,!concurrent))){why="other voice family cannot be prepared";return false;}
 GraphControlMapping tm;if(!decode(t,s.count,o,tm)){why=std::string("target oscillators: ")+tm.reason;return false;}
 for(int i=0;i<4;i++){auto osc=tm.settings.oscillators[i];osc.phase=tm.sourcePhase[i];if(!osc.enabled)continue;
  if(!e.sourcePrepared(i)){if(!e.prepareDormantSource(i,osc,o.editable)){why="target oscillator cannot be prepared";return false;}continue;}
  if(t[25+19*i]!=current[25+19*i]||t[36+19*i]!=current[36+19*i]||t[37+19*i]!=current[37+19*i]){if(!e.prepareAlternateSource(i,osc,o.editable)){why="target oscillator model cannot be prepared";return false;}s.alternateMask|=1u<<i;}}
 return true;}
// Audio side of a preset change (the order of the validated research sequence). false: the instance is in an undefined
// intermediate state and the owner must switch to the prepared cold engine.
inline bool applySwitch(VoiceEngine&e,ParameterControl&c,const Switch&s,int frames){
 const float*t=s.target.data();const float*cur=c.parameters();
 if(!e.releaseNotesForPreset(frames))return false;
 if(s.family){if(!e.switchVoiceFamily())return false;}else if(s.voicing&&!e.setVoicing(s.mode,s.voices))return false;
 if(!e.clearPostForPreset())return false;
 for(int i=0;i<4;i++)if((s.alternateMask&(1u<<i))&&!e.switchToAlternateSource(i))return false;
 if(s.family||s.voicing){c.assumeApplied(0,t[0]);c.assumeApplied(1,t[1]);}
 for(int i=0;i<4;i++)if(s.alternateMask&(1u<<i))for(int k:{0,11,12})c.assumeApplied(25+19*i+k,t[25+19*i+k]);
 for(int id=2;id<s.count;id++){if(t[id]==cur[id])continue;if(ParameterControl::sourceModelId(id)&&(s.alternateMask&(1u<<((id-25)/19))))continue;if(!c.applyDirect(e,id,t[id]))return false;}
 return true;}
}}


#include <array>
#include <memory>
#include <string>
#include <vector>
namespace spirebridge {
class PlayerSession {
 public:
  explicit PlayerSession(EngineSetupOptions options={}):options_(options){}
  const EngineSetupOptions&options()const{return options_;}
  bool loaded()const{return bool(engine_);}
  // ---- editor side (off the audio thread) ----
  SetupStatus load(const float*p,int count){
   SetupStatus st;auto engine=buildEngine(p,count,options_,st);if(!engine)return st;
   ParameterControl control;if(!control.prepare(p,count)){st.ok=false;st.stage="parameter control";return st;}
   engine_=std::move(engine);control_=std::make_unique<ParameterControl>();control_->prepare(p,count);count_=count;
   shadow_.fill(0);for(int i=0;i<count;i++)shadow_[i]=p[i];pendingSwitch_.reset();fallback_.reset();lastRejected_=0;return st;}
  // Cheap support check without keeping the engine (same reasons as load).
  SetupStatus check(const float*p,int count)const{SetupStatus st;auto e=buildEngine(p,count,options_,st);return st;}
  EditResult setParameter(int id,float v){
   collect();EditResult r;if(!engine_){r.reason="no preset loaded";return r;}
   if(id<0||id>=725||!std::isfinite(v)||v<0||v>1){r.reason="invalid parameter id or value";return r;}
   if(id>=count_&&count_==714){r.reason="legacy 714-parameter preset: newer parameter ids are not part of it";return r;}
   if(!prepareEdit(id,v,r.reason))return r;
   const auto q=control_->enqueue(id,v);
   if(q!=ParameterControl::Enqueue::Queued){r.reason=q==ParameterControl::Enqueue::Full?"edit queue full":q==ParameterControl::Enqueue::Unsupported?"parameter not editable live":"invalid edit";return r;}
   shadow_[id]=v;r.accepted=true;return r;}
  SwitchResult selectPreset(const float*t,int count){
   collect();SwitchResult r;if(!engine_){SetupStatus st=load(t,count);r.ok=st.ok;r.reason=st.text();return r;}
   SetupStatus st;auto cold=buildEngine(t,count,options_,st);if(!cold){r.reason=st.text();return r;}
   if(count!=count_){setFallback(std::move(cold),t,count);pendingSwitch_=std::make_unique<Switch>();pendingSwitch_->count=-1;r.ok=true;r.reason="parameter schema differs: cold load";for(int i=0;i<725;i++)shadow_[i]=i<count?t[i]:0.f;return r;}
   auto plan=std::make_unique<Switch>();plan->target.fill(0);for(int i=0;i<count;i++)plan->target[i]=t[i];plan->count=count;
   std::string why;if(!prepareSwitch(*plan,why)){setFallback(std::move(cold),t,count);plan->count=-1;pendingSwitch_=std::move(plan);for(int i=0;i<count;i++)shadow_[i]=t[i];r.ok=true;r.reason="live switch not possible ("+why+"): cold load";return r;}
   pendingSwitch_=std::move(plan);setFallback(std::move(cold),t,count);
   for(int i=0;i<count;i++)shadow_[i]=t[i];r.ok=true;r.live=true;return r;}
  // ---- MIDI for the next block (frame offset inside that block) ----
  // Before the startup callback of a cold load (no note-on allowed there) MIDI waits and arrives at frame 0 of the next block.
  bool midi(int status,int data1,int data2,int frame){if(!engine_)return false;if(engine_->startupCallbackPending()){if(heldMidi_>=256)return false;held_[size_t(heldMidi_++)]={status,data1,data2};return true;}return engine_->enqueue(status,data1,data2,frame);}
  bool setTempo(float bpm){return engine_&&engine_->setHostTempo(bpm);}
  // ---- audio callback ----
  // seconds: monotonic host time (ENV2-4 retrigger rule uses wall time like Native); ppq: host song position in quarters.
  bool render(float*stereo,int frames,double seconds,double ppq){
   if(!engine_||!stereo||frames<1||frames>256){if(stereo)for(int i=0;i<2*std::max(frames,0);i++)stereo[i]=0;return false;}
   if(pendingSwitch_){auto plan=std::move(pendingSwitch_);if(plan->count<0||!applySwitch(*plan,frames))useFallback();} /* count<0: planned cold load */
   if(!engine_->setStepperHostPosition(ppq)){}
   const auto applied=control_->applyPending(*engine_);lastRejected_+=applied.rejected;
   const bool ok=engine_->render(stereo,frames,float(seconds),control_->parameters(),control_->parameterCount());
   if(heldMidi_&&!engine_->startupCallbackPending()){for(int i=0;i<heldMidi_;i++)engine_->enqueue(held_[size_t(i)][0],held_[size_t(i)][1],held_[size_t(i)][2],0);heldMidi_=0;}
   return ok;}
  // ---- state ----
  const float*parameters()const{return shadow_.data();}int parameterCount()const{return count_;}
  unsigned rejectedEdits()const{return lastRejected_;}
  bool usedFallback()const{return usedFallback_;}
  VoiceEngine*engine(){return engine_.get();}
 private:
  using Switch=session::Switch;
  EngineSetupOptions options_;std::unique_ptr<VoiceEngine> engine_;std::unique_ptr<ParameterControl> control_;int count_=0;
  std::array<float,725> shadow_{};std::unique_ptr<Switch> pendingSwitch_;std::unique_ptr<VoiceEngine> fallback_;std::unique_ptr<ParameterControl> fallbackControl_;int fallbackCount_=0;
  unsigned lastRejected_=0;bool usedFallback_=false;std::array<std::array<int,3>,256> held_{};int heldMidi_=0;
  bool prepareEdit(int id,float v,std::string&why){return session::prepareEdit(*engine_,shadow_.data(),count_,options_,id,v,why);}
  bool prepareSwitch(Switch&s,std::string&why){return session::prepareSwitch(*engine_,shadow_.data(),options_,s,why);}
  bool applySwitch(const Switch&s,int frames){return session::applySwitch(*engine_,*control_,s,frames);}
  void setFallback(std::unique_ptr<VoiceEngine> cold,const float*t,int count){fallback_=std::move(cold);fallbackControl_=std::make_unique<ParameterControl>();fallbackControl_->prepare(t,count);fallbackCount_=count;}
  // Editor side: drop the cold fallback engine once a live switch has been applied (never freed on the audio thread).
  void collect(){if(!pendingSwitch_){fallback_.reset();fallbackControl_.reset();}}
  void useFallback(){if(!fallback_)return;engine_=std::move(fallback_);control_=std::move(fallbackControl_);count_=fallbackCount_;usedFallback_=true;}
};
}


// ---- realtime_player.h ----

// Stage 7: the player for a real audio thread. Same editor/audio split as PlayerSession (session_core.h):
//  - editor methods (load, setParameter, selectPreset, collect) take an editor mutex, allocate and prepare off the
//    audio thread, and hand work over through atomics / single-producer queues;
//  - midi() is called by one MIDI producer thread;
//  - render() is the audio callback: no allocation, no lock, no I/O. It never frees memory: replaced engines and
//    switch plans go back to the editor through a retire queue (collect()).
// One engine "slot" = engine + its ParameterControl + parameter count; the audio thread owns the current slot.


#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <thread>
namespace spirebridge {
class RealtimePlayer {
 public:
  struct Slot {std::unique_ptr<VoiceEngine> engine;ParameterControl control;int count=0;unsigned enqueued=0;std::atomic<unsigned> processed{0};}; /* enqueued: editor only */
  struct Midi {int status=0,data1=0,data2=0,frame=0;};
  explicit RealtimePlayer(EngineSetupOptions o={}):options_(o){}
  ~RealtimePlayer(){delete current_.load();delete pendingSlot_.load();Plan*p=pendingPlan_.load();if(p){delete p->fallback;delete p;}collect();}
  RealtimePlayer(const RealtimePlayer&)=delete;RealtimePlayer&operator=(const RealtimePlayer&)=delete;
  // ---- editor (any non-audio thread) ----
  SetupStatus load(const float*p,int count){
   std::lock_guard<std::mutex> lock(editor_);collectLocked();SetupStatus st;Slot*slot=makeSlot(p,count,st);if(!slot)return st;
   if(!waitIdle()){delete slot;st.ok=false;st.stage="audio thread not running (previous preset change not applied)";return st;}
   if(Slot*old=pendingSlot_.exchange(slot))delete old; /* never taken by the audio thread */
   editorSlot_=slot;for(int i=0;i<725;i++)shadow_[i]=i<count?p[i]:0.f;return st;}
  EditResult setParameter(int id,float v){
   std::lock_guard<std::mutex> lock(editor_);collectLocked();EditResult r;
   if(!waitIdle()){r.reason="audio thread not running (previous preset change not applied)";return r;}
   Slot*s=editorSlot_;if(!s){r.reason="no preset loaded";return r;}
   if(id<0||id>=725||!std::isfinite(v)||v<0||v>1){r.reason="invalid parameter id or value";return r;}
   if(id>=s->count&&s->count==714){r.reason="legacy 714-parameter preset: newer parameter ids are not part of it";return r;}
   if(structural(id)&&!drained(*s)){r.reason="audio thread not running (earlier edits not applied)";return r;}
   if(!session::prepareEdit(*s->engine,shadow_.data(),s->count,options_,id,v,r.reason,true))return r;
   const auto q=s->control.enqueue(id,v);if(q!=ParameterControl::Enqueue::Queued){r.reason=q==ParameterControl::Enqueue::Full?"edit queue full":"invalid edit";return r;}s->enqueued++;
   shadow_[id]=v;r.accepted=true;return r;}
  SwitchResult selectPreset(const float*t,int count){
   std::unique_lock<std::mutex> lock(editor_);collectLocked();SwitchResult r;
   if(!waitIdle()){r.reason="audio thread not running (previous preset change not applied)";return r;}
   if(!editorSlot_){lock.unlock();SetupStatus st=load(t,count);r.ok=st.ok;r.reason=st.text();return r;}
   SetupStatus st;Slot*cold=makeSlot(t,count,st);if(!cold){r.reason=st.text();return r;}
   auto plan=std::make_unique<Plan>();plan->fallback=cold;plan->sw.count=count;for(int i=0;i<725;i++)plan->sw.target[i]=i<count?t[i]:0.f;
   if(!drained(*editorSlot_)){delete cold;r.reason="audio thread not running (earlier edits not applied)";return r;}
   std::string why;bool live=count==editorSlot_->count&&session::prepareSwitch(*editorSlot_->engine,shadow_.data(),options_,plan->sw,why,true);
   if(!live){plan->sw.count=-1;r.reason=count!=editorSlot_->count?"parameter schema differs: cold load":"live switch not possible ("+why+"): cold load";}
   for(int i=0;i<725;i++)shadow_[i]=plan->sw.target[i];
   outstanding_.store(true);pendingPlan_.store(plan.release());r.ok=true;r.live=live;return r;}
  // Free engines/plans the audio thread has finished with.
  void collect(){std::lock_guard<std::mutex> lock(editor_);collectLocked();}
  const float*parameters()const{return shadow_.data();}
  int parameterCount(){std::lock_guard<std::mutex> lock(editor_);return editorSlot_?editorSlot_->count:0;}
  // ---- MIDI producer (one thread) ----
  bool midi(int status,int data1,int data2,int frame=0){return midi_.push(Midi{status,data1,data2,frame});}
  // ---- audio callback ----
  bool render(float*stereo,int frames,double seconds,double ppq)noexcept{
   if(!stereo||frames<1||frames>256){return false;}
   if(Slot*s=pendingSlot_.exchange(nullptr)){Slot*old=current_.exchange(s);if(old&&!retiredSlots_.push(old)){/* retire queue full: keep the old slot leaked rather than free on the audio thread */}}
   if(Plan*plan=pendingPlan_.exchange(nullptr)){Slot*cur=current_.load(std::memory_order_relaxed);
    bool ok=cur&&plan->sw.count>=0&&session::applySwitch(*cur->engine,cur->control,plan->sw,frames);
    if(ok){retiredSlots_.push(plan->fallback);}else{Slot*old=current_.exchange(plan->fallback);if(old)retiredSlots_.push(old);fallbackCount_.fetch_add(1);}
    plan->fallback=nullptr;retiredPlans_.push(plan);outstanding_.store(false);}
   Slot*cur=current_.load(std::memory_order_relaxed);if(!cur){for(int i=0;i<2*frames;i++)stereo[i]=0;callbacks_.fetch_add(1);return true;}
   Midi m;while(!cur->engine->startupCallbackPending()&&midi_.pop(m)){ /* startup callback of a cold load: MIDI waits one block */if(!cur->engine->enqueue(m.status,m.data1,m.data2,std::min(std::max(m.frame,0),frames-1)))droppedMidi_.fetch_add(1);}
   cur->engine->setStepperHostPosition(ppq);
   const auto a=cur->control.applyPending(*cur->engine);if(a.rejected)rejected_.fetch_add(a.rejected);if(a.applied+a.rejected)cur->processed.fetch_add(a.applied+a.rejected,std::memory_order_release);
   const bool ok=cur->engine->render(stereo,frames,float(seconds),cur->control.parameters(),cur->control.parameterCount());
   callbacks_.fetch_add(1);return ok;}
  unsigned rejectedEdits()const{return rejected_.load();}
  unsigned fallbacks()const{return fallbackCount_.load();}
  unsigned droppedMidi()const{return droppedMidi_.load();}
  unsigned long long callbacks()const{return callbacks_.load();}
  // Testing/diagnostics: true while a selectPreset() has not been applied by the audio thread.
  bool switchOutstanding()const{return outstanding_.load();}
 private:
  struct Plan {session::Switch sw;Slot*fallback=nullptr;};
  EngineSetupOptions options_;std::mutex editor_;Slot*editorSlot_=nullptr;std::array<float,725> shadow_{};
  std::atomic<Slot*> current_{nullptr},pendingSlot_{nullptr};std::atomic<Plan*> pendingPlan_{nullptr};std::atomic<bool> outstanding_{false};
  SpscQueue<Slot*,64> retiredSlots_;SpscQueue<Plan*,64> retiredPlans_;SpscQueue<Midi,1024> midi_;
  std::atomic<unsigned> rejected_{0},fallbackCount_{0},droppedMidi_{0};std::atomic<unsigned long long> callbacks_{0};
  // Structural preparation reads engine configuration that queued edits change: wait until the audio thread applied them.
  static bool structural(int id){return id==0||id==1||(id>=21&&id<=100)||(id>=438&&id<=441);}
  bool drained(Slot&s){const auto start=std::chrono::steady_clock::now();while(s.processed.load(std::memory_order_acquire)!=s.enqueued){if(std::chrono::steady_clock::now()-start>std::chrono::seconds(2))return false;std::this_thread::sleep_for(std::chrono::microseconds(100));}return true;}
  Slot*makeSlot(const float*p,int count,SetupStatus&st){auto e=buildEngine(p,count,options_,st);if(!e)return nullptr;auto*s=new Slot;s->engine=std::move(e);s->control.prepare(p,count);s->count=count;st.ok=true;return s;}
  // The previous editor hand-over must be taken by the audio thread before the editor relies on which slot is current.
  // A preset change (live or cold fallback) must be applied before the editor knows which slot is current. A slot
  // handed over by load() but not yet taken stays the editor's slot (its edits wait in its own queue).
  bool waitIdle(){const auto start=std::chrono::steady_clock::now();
   while(outstanding_.load()){if(std::chrono::steady_clock::now()-start>std::chrono::seconds(2))return false;std::this_thread::sleep_for(std::chrono::microseconds(200));}
   if(Slot*pending=pendingSlot_.load())editorSlot_=pending;else if(Slot*c=current_.load())editorSlot_=c;return true;}
  void collectLocked(){Slot*s;while(retiredSlots_.pop(s))delete s;Plan*p;while(retiredPlans_.pop(p)){delete p->fallback;delete p;}}
};
}

