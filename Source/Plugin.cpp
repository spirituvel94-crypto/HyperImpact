#include <juce_audio_utils/juce_audio_utils.h>
using namespace juce;

static const int NP = 20;
static const char* NAMES[NP] = {"Sub","Pitch","Punch","Crack","Shh","Tone","Sweep","Riser","Laser","Metal",
                                "Build","Tail","Reverb","Size","Drive","Low Cut","Bright","Duck","Width","Output"};
static const float BEATS[7] = {0.f,.5f,1.f,2.f,4.f,8.f,16.f};
static const char* CATS[7] = {"CLEAN","SHH","RISER","REVERSE","LASER","DARK","HI-TECH"};
struct Preset { const char* name; const char* v; };
// sub pitch punch crack shh tone sweep riser laser metal build tail verb size drive lowcut bright duck width
static const Preset P[56] = {
 {"Crystal Slam","7375360000042421926"},{"Glass Drop","8263270000052521927"},{"Pure Boom","9252150000051310804"},{"Tight Snap","5487240000021211935"},
 {"Open Air","6365480000053631928"},{"Silver Hit","4576550000043532947"},{"Deep Polish","9144140000062420705"},{"Drop Ready","6385350000032422935"},
 {"Kick Friend Shh","0043870000042425869"},{"Bass Space Shh","0002980000053536859"},{"White Splash","2054990000042524949"},{"Short Tss","0033790000021215937"},
 {"Wide Wash","1023870000065735869"},{"Sidechain Shh","0044880000052527869"},{"Airy Lift","0002990000064648959"},{"Punchy Shh","5375770000042424857"},
 {"One Bar Rise","7364450604052521927"},{"Two Beat Rise","6374350503042421927"},{"Big Ascent","8264462805063631928"},{"Siren Climb","4354260912052632937"},
 {"Noise Rise","5263578304053531938"},{"Half Beat Zip","5473240801032322925"},{"Eight Bar Edge","8364462806074730828"},{"Clean Riser Hit","6365350604042421936"},
 {"Reverse Sweep","6263459004052531938"},{"Short Suck","5374349002032421937"},{"Long Inhale","7263459005063631938"},{"Reverse Shh","0003679004042525859"},
 {"Vacuum Slam","9253239003052420918"},{"Ghost Reverse","2002569004065845839"},{"Snap Back","4386349001022212945"},{"Epic Reverse","8264469206064741928"},
 {"Laser Riser","5364342764042532937"},{"Zap Impact","6384350080032422935"},{"Photon Drop","8274240090052521926"},{"Plasma Rise","4353461873053533948"},
 {"Ray Gun Shh","1044780090042525949"},{"Warp Charge","7364353854052631937"},{"Twin Beam","3473350192043533949"},{"Orbit Launch","6263464965064742938"},
 {"Abyss","9151030005085830438"},{"Black Metal","8142120008074830539"},{"Ritual Gong","5231020009086920549"},{"Doom Sub","9062020002072421303"},
 {"Cursed Reverse","7131038006074830549"},{"Swamp Hit","8152241004064741636"},{"Night Terror","6121142307085930539"},{"Iron Door","7243250008053641625"},
 {"Neuro Smash","8486460022031319934"},{"Hyper Slam","9496570030042429935"},{"200 BPM Punch","8598350020021218935"},{"Rage Laser","7487461080032429946"},
 {"Nuclear Drop","9385560045053529928"},{"Machine Burst","6497650127022219958"},{"Core Breaker","9598460012032318925"},{"Final Boss","9486571756053538938"}};

struct Svf {
  float a=0,b=0,lp=0,bp=0,hp=0;
  void run(float in,float cut,float sr,float k=1.4f){
    float g=std::tan(MathConstants<float>::pi*jlimit(20.f,sr*.45f,cut)/sr), a1=1.f/(1.f+g*(g+k));
    float v3=in-b, v1=a1*a+g*a1*v3, v2=b+g*v1; a=2*v1-a; b=2*v2-b; lp=v2; bp=v1; hp=in-k*v1-v2; }
};

class Proc : public AudioProcessor {
public:
  AudioProcessorValueTreeState state;
  std::atomic<bool> audition{false};
  std::atomic<float> level{0};
  int program=0;
  static AudioProcessorValueTreeState::ParameterLayout layout(){
    AudioProcessorValueTreeState::ParameterLayout l;
    for(int i=0;i<NP;++i){ float d = i<19 ? (P[0].v[i]-'0')/9.f : .75f;
      l.add(std::make_unique<AudioParameterFloat>(ParameterID{"p"+String(i),1},NAMES[i],NormalisableRange<float>(0.f,1.f),d)); }
    return l; }
  Proc() : AudioProcessor(BusesProperties().withOutput("Out",AudioChannelSet::stereo(),true)), state(*this,nullptr,"S",layout()){}
  void load(int n){ program=jlimit(0,55,n);
    for(int i=0;i<19;++i) state.getParameter("p"+String(i))->setValueNotifyingHost((P[program].v[i]-'0')/9.f); }

  float sr=44100, ph[8]={}, note=1, vel=1, click[2]={}, last[2]={}, bpm=200;
  int64 n=0; bool on=false; Random rng; Reverb reverb; AudioBuffer<float> send;
  Svf shh[2], swp[2], ris, crk, hp[2], lp[2];

  void prepareToPlay(double s,int block) override { sr=(float)s; reverb.setSampleRate(s); reverb.reset(); send.setSize(2,jmax(block,8192)); on=false; }
  void releaseResources() override {}
  bool isBusesLayoutSupported(const BusesLayout& l) const override { return l.getMainOutputChannelSet()==AudioChannelSet::stereo(); }

  void hit(int midi,float v){ click[0]=last[0]; click[1]=last[1]; n=0; on=true; vel=.4f+.6f*v;
    note=std::pow(2.f,(midi-60)/12.f); for(auto& x:ph) x=0; ris={}; crk={}; for(int c=0;c<2;++c){shh[c]={};swp[c]={};} }
  float osc(int i,float f){ ph[i]+=jmin(f,sr*.45f)/sr; ph[i]-=std::floor(ph[i]); return std::sin(MathConstants<float>::twoPi*ph[i]); }
  float saw(int i,float f){ float d=jmin(f,sr*.45f)/sr; ph[i]+=d; if(ph[i]>=1) ph[i]-=1; float t=ph[i], s=2*t-1;
    if(t<d){ float x=t/d; s-=x+x-x*x-1; } else if(t>1-d){ float x=(t-1)/d; s-=x*x+x+x+1; } return s; }
  float noise(){ return rng.nextFloat()*2-1; }

  void processBlock(AudioBuffer<float>& buf, MidiBuffer& midi) override {
    ScopedNoDenormals nd; buf.clear();
    if(auto* h=getPlayHead()) if(auto pos=h->getPosition()) if(auto b=pos->getBpm()) bpm=(float)*b;
    float p[NP]; for(int i=0;i<NP;++i) p[i]=state.getRawParameterValue("p"+String(i))->load();
    if(audition.exchange(false)) hit(60,1.f);
    auto it=midi.begin(); float peak=0;
    const int total=buf.getNumSamples();
    for(int start=0; start<total; ){
      const int len=jmin(total-start, send.getNumSamples()); send.clear();
      float* out[2]={buf.getWritePointer(0)+start, buf.getWritePointer(1)+start};
      float* sn[2]={send.getWritePointer(0), send.getWritePointer(1)};
      for(int i=0;i<len;++i){
        while(it!=midi.end() && (*it).samplePosition<=start+i){ auto m=(*it).getMessage(); if(m.isNoteOn()) hit(m.getNoteNumber(),m.getFloatVelocity()); ++it; }
        float mono=0, fx=0, st[2]={0,0};
        if(on){
          const float t=n/sr, beat=60.f/jmax(40.f,bpm), build=BEATS[roundToInt(p[10]*6)]*beat;
          const float tail=.15f+p[11]*p[11]*5.f, u=t-build, base=(30+p[1]*50)*note;
          if(u<0){
            const float x=t/build, fade=jmin(1.f,-u/.008f);
            const float sc=300*std::pow(40.f,x);
            for(int c=0;c<2;++c){ swp[c].run(noise(),sc*(c?1.06f:1.f),sr,.6f); st[c]+=swp[c].bp*p[6]*x*x*x*.55f*fade; }
            const float f=base*2*std::pow(8.f,x);
            const float s=saw(5,f)+saw(6,f*1.009f)+saw(7,f*.991f);
            ris.run(s,f*6,sr); fx+=ris.lp*p[7]*x*x*.18f*fade;
          } else {
            const float fadeIn=jmin(1.f,u/.0007f);
            const float sub=osc(0,base*(1+3*std::exp(-u/.03f)))*std::exp(-u/(tail*.4f))*p[0]*.7f;
            const float punch=osc(1,(90+400*std::exp(-u/.012f))*note)*std::exp(-u/.08f)*p[2]*.6f;
            crk.run(noise(),3500,sr); const float crack=crk.hp*std::exp(-u/.012f)*p[3]*.55f;
            mono+=(sub+punch+crack)*fadeIn;
            const float cut=1500+p[5]*p[5]*9000, e=std::exp(-u/(tail*.3f))*p[4]*.45f;
            for(int c=0;c<2;++c){ shh[c].run(noise(),cut,sr); st[c]+=(shh[c].hp*.6f+shh[c].bp*.4f)*e*fadeIn;
              if(build<=0){ swp[c].run(noise(),200+12000*std::exp(-u/(tail*.25f)),sr,.5f); st[c]+=swp[c].bp*p[6]*.4f*std::exp(-u/(tail*.4f))*fadeIn; } }
            const float lz=osc(2,(180+5000*std::exp(-u/.06f))*note);
            fx+=lz*std::exp(-u/.18f)*p[8]*.35f*fadeIn;
            const float me=std::exp(-u/(tail*.45f));
            const float mod=osc(3,base*4.243f)*me;
            ph[4]+=base*3/sr; ph[4]-=std::floor(ph[4]);
            fx+=std::sin(MathConstants<float>::twoPi*ph[4]+4*mod)*me*p[9]*.3f*fadeIn;
            if(u>tail*3+.3f) on=false;
          }
          ++n;
        }
        float duck=1;
        if(on){ const float beat=60.f/jmax(40.f,bpm), u=n/sr-BEATS[roundToInt(p[10]*6)]*beat;
          if(u>beat*.5f) duck=1-p[17]*std::exp(-std::fmod(u,beat)/(beat*.18f))*jmin(1.f,std::fmod(u,beat)/.004f); }
        for(int c=0;c<2;++c){
          const float other=(st[0]+st[1])*.5f, side=other+(st[c]-other)*p[18]*1.6f;
          out[c][i]=(mono+(fx+side)*duck)*vel;
          sn[c][i]=(side+fx+mono*.04f)*vel;
        }
      }
      Reverb::Parameters rp; rp.roomSize=.3f+.68f*p[13]; rp.damping=.25f; rp.width=p[18]; rp.wetLevel=.33f; rp.dryLevel=0;
      reverb.setParameters(rp); reverb.processStereo(sn[0],sn[1],len);
      const float g=1+p[14]*4, low=20+p[15]*p[15]*280, high=2500*std::pow(8.f,p[16]), gain=p[19]*p[19]*1.6f;
      for(int i=0;i<len;++i) for(int c=0;c<2;++c){
        float x=out[c][i]+sn[c][i]*p[12]*.9f;
        x=std::tanh(x*g)/(1+p[14]*.15f);
        hp[c].run(x,low,sr); lp[c].run(hp[c].hp,high,sr);
        x=(lp[c].lp+click[c])*gain; click[c]*=.99f;
        x=jlimit(-.98f,.98f,x); last[c]=gain>0?x/gain:0; out[c][i]=x; peak=jmax(peak,std::abs(x));
      }
      start+=len;
    }
    level=jmax(peak, level.load()*.9f);
  }

  AudioProcessorEditor* createEditor() override;
  bool hasEditor() const override { return true; }
  const String getName() const override { return "HyperImpact"; }
  bool acceptsMidi() const override { return true; }
  bool producesMidi() const override { return false; }
  double getTailLengthSeconds() const override { return 12; }
  int getNumPrograms() override { return 56; }
  int getCurrentProgram() override { return program; }
  void setCurrentProgram(int i) override { if(i!=program) load(i); }
  const String getProgramName(int i) override { return P[jlimit(0,55,i)].name; }
  void changeProgramName(int,const String&) override {}
  void getStateInformation(MemoryBlock& d) override { auto s=state.copyState(); s.setProperty("program",program,nullptr); if(auto x=s.createXml()) copyXmlToBinary(*x,d); }
  void setStateInformation(const void* d,int s) override { if(auto x=getXmlFromBinary(d,s)){ auto t=ValueTree::fromXml(*x); program=t.getProperty("program",0); state.replaceState(t); } }
};

struct Look : LookAndFeel_V4 {
  Look(){ setColour(Slider::textBoxOutlineColourId,Colours::transparentBlack); }
  void drawRotarySlider(Graphics& g,int x,int y,int w,int h,float v,float a0,float a1,Slider&) override {
    auto c=Rectangle<float>((float)x,(float)y,(float)w,(float)h).getCentre(); const float r=jmin(w,h)*.5f-2;
    for(int i=0;i<15;++i){ const float f=i/14.f, a=a0+(a1-a0)*f;
      g.setColour(f<=v+.001f ? Colour::fromHSV(.92f+f*.22f,.9f,1.f,1.f) : Colour(0xff33203f));
      g.drawLine({c.getPointOnCircumference(r*.72f,a),c.getPointOnCircumference(r,a)},3.f); }
    Path hex; hex.addPolygon(c,6,r*.58f,a0+(a1-a0)*v);
    g.setColour(Colour(0xff201030)); g.fillPath(hex); g.setColour(Colour(0xffffd23f)); g.strokePath(hex,PathStrokeType(1.5f));
    g.drawLine({c,c.getPointOnCircumference(r*.55f,a0+(a1-a0)*v)},2.5f); }
};

class Ed : public AudioProcessorEditor, private Timer {
  Proc& pr; Look look; Slider k[NP]; Label lab[NP];
  std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> at[NP];
  TextButton cat[7], pre[8], hitB{"HIT"}; int shown=0, seen=-1; float ring=0, spin=0;
public:
  Ed(Proc& p):AudioProcessorEditor(p),pr(p){
    setLookAndFeel(&look);
    for(int i=0;i<NP;++i){ k[i].setSliderStyle(Slider::RotaryHorizontalVerticalDrag); k[i].setTextBoxStyle(Slider::NoTextBox,false,0,0);
      k[i].setPopupDisplayEnabled(true,false,this); addAndMakeVisible(k[i]);
      at[i]=std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(pr.state,"p"+String(i),k[i]);
      lab[i].setText(NAMES[i],dontSendNotification); lab[i].setJustificationType(Justification::centred); addAndMakeVisible(lab[i]); }
    for(int i=0;i<7;++i){ cat[i].setButtonText(CATS[i]); addAndMakeVisible(cat[i]); cat[i].onClick=[this,i]{ show(i); }; }
    for(int i=0;i<8;++i){ addAndMakeVisible(pre[i]); pre[i].onClick=[this,i]{ pr.load(shown*8+i); pr.audition=true; show(shown); }; }
    addAndMakeVisible(hitB); hitB.setColour(TextButton::buttonColourId,Colour(0xffff2e63));
    hitB.onClick=[this]{ pr.audition=true; };
    show(pr.program/8); setSize(940,620); startTimerHz(30); }
  ~Ed() override { setLookAndFeel(nullptr); }
  void show(int c){ shown=c; seen=pr.program;
    for(int i=0;i<7;++i) cat[i].setColour(TextButton::buttonColourId,Colour(i==c?0xffc2185b:0xff2a1638));
    for(int i=0;i<8;++i){ pre[i].setButtonText(P[c*8+i].name);
      pre[i].setColour(TextButton::buttonColourId,Colour(c*8+i==pr.program?0xffff7b00:0xff1c0f2b)); } }
  void timerCallback() override { if(seen!=pr.program) show(pr.program/8); ring=pr.level; spin+=.02f+ring*.15f; repaint(0,0,940,260); }
  void paint(Graphics& g) override {
    g.fillAll(Colour(0xff0d0618));
    const Point<float> c(470,135);
    for(int i=0;i<60;++i){ const float a=i*MathConstants<float>::twoPi/60+spin*.2f, len=80+ring*360*(.4f+.6f*std::abs(std::sin(i*7.3f+spin)));
      g.setColour(Colour::fromHSV(.92f+.22f*(i%10)/10.f,.9f,1.f,.15f+ring*.6f)); g.drawLine({c.getPointOnCircumference(70,a),c.getPointOnCircumference(len,a)},2.f); }
    for(int i=1;i<=4;++i){ const float r=52+i*14*(1+ring); g.setColour(Colour(0xffffd23f).withAlpha(.35f/i)); g.drawEllipse(c.x-r,c.y-r,r*2,r*2,2.f); }
    g.setColour(Colours::white); g.setFont(FontOptions(34.f,Font::bold));
    g.drawText("HYPER",24,20,260,36,Justification::left); g.setColour(Colour(0xffff2e63)); g.drawText("IMPACT",24,54,260,36,Justification::left);
    g.setColour(Colour(0xffffd23f)); g.setFont(FontOptions(18.f)); g.drawText(P[pr.program].name,660,30,260,30,Justification::right);
  }
  void resized() override {
    hitB.setBounds(420,85,100,100);
    for(int i=0;i<7;++i) cat[i].setBounds(16+i*130,250,126,30);
    for(int i=0;i<8;++i) pre[i].setBounds(16+(i%4)*228,288+(i/4)*40,224,34);
    for(int i=0;i<NP;++i){ const int x=20+(i%10)*90, y=380+(i/10)*115; k[i].setBounds(x+10,y,70,80); lab[i].setBounds(x,y+80,90,20); } }
};
AudioProcessorEditor* Proc::createEditor(){ return new Ed(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter(){ return new Proc(); }
