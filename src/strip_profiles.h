#pragma once
#include <array>

// ReaNuage modular strip profiles, based on the REAPER 7.86 probe
// (2026-12-11). These are descriptors, not DSP or routing instructions.
// Validate FX identity and the expected parameter name/identifier at runtime
// before binding. The host's formatted values are authoritative.
// Read-only metering parameters MUST NOT be exposed as writable controls.
namespace StripProfiles {
enum class Role { Gate, Comp, Tools, Sat, Limit };
enum class GR { Unavailable, HostNamedConfig, Parameter, NativeMixerOnly };
struct Control {
  const char* label=nullptr;
  const char* ident=nullptr;
  const char* name=nullptr;
  int probeIndex=-1;
  int choices=0; // discrete choices, zero for continuous values
  bool toggle=false;
  int minChoice=0; // e.g. skip the five deprecated 1175 ratios
};
struct Model {
  Role role;
  const char* name;
  const char* originalName;
  const char* fxIdentSuffix;
  int inputs, outputs; // observed pins, not maximum bus capability
  GR gr;
  Control grParam;
  int pdcSamples; // observed default only
  std::array<Control,7> primary;
  std::array<Control,7> alternate;
  // 0-based slots after TYPE (encoder 1). Primary inline uses the first
  // two useful controls, rather than imposing identical DSP on every model.
};
inline constexpr Control C(const char* label,const char* ident,const char* name,int index,int choices=0,bool toggle=false,int minChoice=0) {
  return {label,ident,name,index,choices,toggle,minChoice};
}
inline constexpr Model models[]={
 {Role::Gate,"Noise Gate","VST: ReaGate (Cockos)","reagate.dll<1919248244",4,2,GR::Unavailable,{},0,
  {C("THRESHOLD","0:_Threshold","Threshold",0),C("RELEASE","2:_Release","Release",2),C("ATTACK","1:_Attack","Attack",1),C("DRY","9:_Dry","Dry",9),C("HPF","6:_Hipass","Hipass",6),C("LPF","5:_Lowpass","Lowpass",5),C("HOLD","4:_Hold","Hold",4)},
  {C("HYST","12:_Hysteresis","Hysteresis",12),C("RMS","14:_RMS_size","RMS size",14),C("PRE-OPEN","3:_Pre_open","Pre-open",3),C("WET","10:_Wet","Wet",10),C("FILTER PREVIEW","13:_Preview_Filter","Preview Filter",13,2,true),{}, {}}},
 {Role::Comp,"Standard Comp","VST: ReaComp (Cockos)","reacomp.dll<1919247213",4,2,GR::HostNamedConfig,{},0,
  {C("THRESHOLD","0:_Threshold","Threshold",0),C("RATIO","1:_Ratio","Ratio",1),C("ATTACK","2:_Attack","Attack",2),C("RELEASE","3:_Release","Release",3),C("MAKEUP","11:_Wet","Wet",11),C("KNEE","14:_Knee","Knee",14),C("RMS","13:_RMS_size","RMS size",13)},
  {C("AUTO RELEASE","16:_Auto_Release","Auto Release",16,2,true),C("AUTO MAKEUP","15:_Auto_Make_Up_Gain","Auto Make Up Gain",15,2,true),C("HPF","7:_Hipass","Hipass",7),C("LPF","6:_Lowpass","Lowpass",6),C("DRY","10:_Dry","Dry",10),C("PRE-COMP","4:_Pre_comp","Pre-comp",4),C("FILTER PREVIEW","12:_Filter_Preview","Filter Preview",12,2,true)}},
 {Role::Comp,"FET Comp","JS: 1175 Compressor","sstillwell/1175",2,2,GR::NativeMixerOnly,{},0,
  {C("THRESHOLD","0","Threshold (dB)",0),C("OUTPUT","2","Gain (dB)",2),C("ATTACK","3","Attack (uS)",3),C("RELEASE","4","Release (mS)",4),C("RATIO","1","Ratio",1,10,false,5),C("MIX","5","Mix (%)",5),{}},{}},
 {Role::Comp,"Tube Comp","JS: Fairly Childish Compressor/Limiter","sstillwell/fairlychildish",2,2,GR::Parameter,C("GR","7","Gain Reduction",7),0,
  {C("THRESHOLD","0","Threshold (dB)",0),C("OUTPUT","2","Makeup Gain",2),C("TIME CONST","4","Time Constant",4,6),C("BIAS","1","Bias",1),C("AGC","3","AGC",3,4,false,2),C("RMS","5","Level Detector RMS Window",5),{}},{}},
 {Role::Tools,"De-Esser","JS: De-esser","Liteon/deesser",2,2,GR::Unavailable,{},0,
  {C("RATIO","6","Ratio",6),C("TIME CONST","7","Time Constants",7,3),C("THRESHOLD","5","Threshold (dB)",5),C("FREQ","3","Frequency (Hz)",3),C("BANDWIDTH","4","Bandwidth (Oct)",4),C("OUTPUT","8","Gain (-inf/+24dB)",8),{}},
  {C("PROCESSING","0","Processing",0,2,true),C("TARGET","1","Target Type",1,2,true),C("MONITOR","2","Monitor",2,2,true),{},{},{},{}}},
 {Role::Tools,"Envelope Shaper","JS: Transient Controller 2","ReaTeam JSFX/Dynamic/ersh_Transient Controller 2.jsfx",2,2,GR::Unavailable,{},0,
  {C("ATTACK","0","Attack (%)",0),C("SUSTAIN","1","Sustain (%)",1),C("TRANS DECAY","3","Transient Detector decay",3),C("OUTPUT","2","Output (dB)",2),C("ATTACK DECAY","4","Attack Detector decay",4),C("SUSTAIN DECAY","5","Sustain Detector decay",5),C("RELEASE RATE","7","Gain Release Rate dB/sec",7)},
  {C("SLOW RELEASE","6","Use slow gain release",6,2,true),{},{},{},{},{},{}}},
 {Role::Sat,"Tube Saturation","JS: JClones_DaTube","JSFXClones/jsfx/JClones_DaTube.jsfx",12,12,GR::Unavailable,{},0,
  {C("DRIVE","0","Drive, %",0),C("OUTPUT","2","Output Gain, dB",2),C("BALANCE","1","Balance, %",1),C("BIT REDUCE","3","Bit Reduction",3,2,true),C("FOLD BACK","4","Fold Back",4,2,true),{},{}},{}},
 {Role::Sat,"Tape Saturation","JS: JClones_DuTape","JSFXClones/jsfx/JClones_DuTape.jsfx",12,12,GR::Unavailable,{},0,
  {C("INPUT","0","Input, dB",0),C("OUTPUT","1","Output, dB",1),C("MACHINE","2","Machine Brand",2,6),C("SPEED","3","Speed",3,3),C("NOISE RED","4","Noise Reduction",4,4),C("DITHER","5","Dithering",5,2,true),{}},{}},
 {Role::Sat,"Tape Head","JS: JClones_TapeHead","JSFXClones/jsfx/JClones_TapeHead.jsfx",12,12,GR::Unavailable,{},0,
  {C("DRIVE","0","Drive",0),C("OUTPUT","1","Trim, dB",1),C("COLOR","2","Color",2,3),C("CLIP","3","Clip",3,2,true),{},{},{}},{}},
 {Role::Limit,"Brickwall Limiter","VST: ReaLimit (Cockos)","realimit.dll<1919708532",2,2,GR::HostNamedConfig,{},480,
  {C("THRESHOLD","0:_Threshold","Threshold",0),C("RELEASE RATE","2:_Release","Release",2),C("CEILING","1:_Ceiling","Ceiling",1),{},{},{},{}},{}}
};
static_assert(sizeof(models)/sizeof(models[0])==10,"Expected ten modular dynamics profiles");
} // namespace StripProfiles
