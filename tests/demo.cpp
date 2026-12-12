#include "../Source/dsp/AmpModel.h"
#include <cstdio>
using namespace amp;
// plucked-string-ish test riff: palm-muted E5 chugs then an open power chord, three settings
static double pluck(double t, double f, double decay){ double s=0; for(int h=1;h<=12;h++) s+=std::sin(2*kPi*f*h*t)/h*std::exp(-decay*h*0.35*t); return s*std::exp(-decay*t); }
int main(){
  const double fs=96000; FILE* f=fopen("/tmp/demo.f32","wb");
  struct Set{bool od; bool dist; double gain;} sets[3]={{false,false,0},{false,true,0},{true,true,0}};
  for(auto s: sets){
    AmpModel m; m.prepare(fs); m.odOn=s.od; m.pre.distortionOn=s.dist; m.pre.volume=s.dist?0.6:0.55; m.pre.master=0.5; m.od.drive=0.3; m.od.level=0.7; m.update();
    const double bar=2.4; int n=(int)(fs*bar*1.0);
    for(int i=0;i<n;i++){ double t=i/fs, x=0;
      double beat=0.15; int k=(int)(t/beat); double tl=t-k*beat;
      if(t<1.2) x=0.5*(pluck(tl,82.41,9)+pluck(tl,123.47,9)); else { double tt=t-1.2; x=0.4*(pluck(tt,82.41,1.5)+pluck(tt,123.47,1.5)+pluck(tt,164.81,1.5)); }
      float y=(float)m.process(x*0.6); fwrite(&y,4,1,f);}
  }
  fclose(f);
}
