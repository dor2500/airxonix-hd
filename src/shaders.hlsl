cbuffer Frame : register(b0) {
  row_major float4x4 VP; row_major float4x4 SVP; row_major float4x4 InvVP;
  float4 Cam;      // xyz, time
  float4 Sun;      // dir to light, ambient
  float4 Screen;   // w,h,1/w,1/h
  float4 Opt;      // exposure, fade, reflection plane y, quality
  float4 Fx;       // x: shadow texel, y: has reflection, z: ssao, w: field on
  float4 Mood;     // x: 0 day, 1 sunset, 2 night, 3 northern lights
  float4 CamR; float4 CamD;     // right and down of the camera, for sprites
  float4 LPos[2]; float4 LCol[2];   // two small moving lights: xyz + radius, colour
};
cbuffer Obj : register(b1) {
  row_major float4x4 World;
  float4 Color;    // rgb tint, a
  float4 P;        // x: light mode (0 baked,1 lit), y: atlas, z: alpha mode, w: baked light
  float4 Mat;      // rough, metal, emissive, normal strength
};
Texture2D TAlb : register(t0); Texture2D TMat : register(t1); Texture2D TNrm : register(t2);
Texture2D<float> TShadow : register(t3); TextureCube TEnv : register(t4); Texture2D TRefl : register(t5);
SamplerState SAniso : register(s0); SamplerState SLin : register(s1); SamplerComparisonState SCmp : register(s2); SamplerState SWrap : register(s3);

struct VIn { float3 p:POSITION; float3 n:NORMAL; float2 uv:TEXCOORD0; float4 c:COLOR0; };
struct VOut { float4 pos:SV_Position; float3 wp:TEXCOORD1; float3 n:NORMAL; float2 uv:TEXCOORD0; float4 c:COLOR0; float clip:SV_ClipDistance0; };

VOut vsMesh(VIn i) {
  VOut o; float4 w = mul(float4(i.p,1), World);
  o.wp = w.xyz; o.pos = mul(w, VP); o.n = mul(float4(i.n,0), World).xyz; o.uv = i.uv; o.c = i.c;
  o.clip = Opt.w < 0 ? w.y - Opt.z : 1; return o;
}
VOut vsSpr(VIn i) { VOut o; float3 w=i.p+CamR.xyz*i.n.x+CamD.xyz*i.n.y; o.wp=w; o.pos=mul(float4(w,1),VP); o.n=float3(0,1,0); o.uv=i.uv; o.c=i.c; o.clip=Opt.w<0 ? w.y-Opt.z : 1; return o; }
struct SOut { float4 pos:SV_Position; float2 uv:TEXCOORD0; };
SOut vsShadow(VIn i) { SOut o; o.pos = mul(mul(float4(i.p,1), World), SVP); o.uv=i.uv; return o; }

float3 lin(float3 c) { return c*c*(c*0.3053+0.6822)+c*0.0125; }
float3 srgb(float3 c) { c=max(c,0); return max(1.055*pow(c,0.41667)-0.055,0); }

float hash12(float2 p){ float3 p3=frac(float3(p.xyx)*.1031); p3+=dot(p3,p3.yzx+33.33); return frac((p3.x+p3.y)*p3.z); }

float shadow(float3 wp, float3 n, float2 sp) {
  float4 s = mul(float4(wp + n*0.0008,1), SVP);
  float2 uv = s.xy*float2(.5,-.5)+.5;
  if (any(uv<0)||any(uv>1)) return 1;
#ifdef LITE      // the light versions are for PCs without a graphics card
  return TShadow.SampleCmpLevelZero(SCmp, uv, s.z+.0012);
#else
  float z = s.z + 0.0006, a = hash12(sp)*6.2832, r=0; 
  float ca=cos(a), sa=sin(a);
  // blocker search then PCF with contact-hardening penumbra
  float bl=0, bc=0;
  [unroll] for (int k=0;k<8;k++){ float rr=sqrt((k+.5)/8.0), th=k*2.39996; float2 d=float2(cos(th),sin(th))*rr; d=float2(d.x*ca-d.y*sa,d.x*sa+d.y*ca);
    float q=TShadow.SampleLevel(SLin, uv+d*Fx.x*14,0); if(q>z){bl+=q;bc++;} }
  if(bc<1) return 1;
  float pen = clamp((bl/bc-z)*160, 1.6, 12);
  [unroll] for (int j=0;j<20;j++){ float rr=sqrt((j+.5)/20.0), th=j*2.39996; float2 d=float2(cos(th),sin(th))*rr; d=float2(d.x*ca-d.y*sa,d.x*sa+d.y*ca);
    r+=TShadow.SampleCmpLevelZero(SCmp, uv+d*Fx.x*pen, z); }
  return r/20;
#endif
}
float3 perturb(float3 N, float3 wp, float2 uv, float s, bool wrapT) {
#ifdef LITE
  return N;
#else
  float3 t = (wrapT? TNrm.Sample(SWrap,uv) : TNrm.Sample(SAniso,uv)).xyz*2-1;
  t.xy*=s;
  float3 dp1=ddx(wp), dp2=ddy(wp); float2 d1=ddx(uv), d2=ddy(uv);
  float3 a=cross(dp2,N), b=cross(N,dp1);
  float3 T=a*d1.x+b*d2.x, B=a*d1.y+b*d2.y; float m=max(dot(T,T),dot(B,B));
  if(m<1e-20) return N; float inv=rsqrt(m);
  return normalize(T*inv*t.x + B*inv*t.y + N*t.z);
#endif
}
float3 F_s(float3 f0,float v){ return f0+(1-f0)*pow(1-v,5); }
float3 envBRDF(float3 f0,float rough,float nv){
  float4 c0=float4(-1,-.0275,-.572,.022), c1=float4(1,.0425,1.04,-.04); float4 r=rough*c0+c1;
  float a=min(r.x*r.x,exp2(-9.28*nv))*r.x+r.y; float2 ab=float2(-1.04,1.04)*a+r.zw; return f0*ab.x+ab.y; }

float3 skyColor(float3 d, float t, bool sun);
float3 moodSun(){ return Mood.x<.5 ? 1 : Mood.x<1.5 ? float3(1.2,.66,.36) : Mood.x<2.5 ? float3(.34,.46,.86)*.75 : float3(.42,.80,.82)*.7; }
float3 moodAmb(){ return Mood.x<.5 ? 1 : Mood.x<1.5 ? float3(1.0,.74,.84) : Mood.x<2.5 ? float3(.42,.50,.86) : float3(.42,.74,.80); }
float3 lamps(float3 wp, float3 N){ float3 r=0; [unroll] for(int k=0;k<2;k++){ float3 d=LPos[k].xyz-wp; float q=dot(d,d), f=saturate(1-q/max(LPos[k].w*LPos[k].w,1e-9)); r+=LCol[k].rgb*f*f*(saturate(dot(N,d)*rsqrt(q+1e-9))*.8+.2); } return r; }
// sea, clouds or land around the field; Mat.z = -1 water, -2 clouds, -3 land
float4 outside(VOut i) {
  float3 toC=Cam.xyz-i.wp; float dist=length(toC); float3 V=toC/dist; float t=Cam.w; float2 uv=i.uv; float far=1-exp(-dist*dist*.35); float3 c;
#ifdef LITE
  float3 hz=TEnv.SampleLevel(SLin,float3(-V.x,.02,-V.z),4).rgb;
#else
  float3 hz=skyColor(normalize(float3(-V.x,.02,-V.z)),0,false);
#endif
  if (Mat.z > -1.5) {
    float2 a=TNrm.Sample(SWrap,uv*.9+float2(t*.011,t*.007)).xy+TNrm.Sample(SWrap,uv*1.7-float2(t*.013,-t*.009)).xy+TNrm.Sample(SWrap,uv*.23+float2(-t*.004,t*.005)).xy*1.4-1.7;
    a*=.55*exp(-dist*1.2); float3 N=normalize(float3(a.x,1,a.y)); float3 base=lin(TAlb.Sample(SWrap,uv*.6+a*.10+float2(t*.006,0)).rgb);
    float sh=shadow(i.wp,float3(0,1,0),i.pos.xy), nv=saturate(dot(N,V)), fr=.03+.97*pow(1-nv,5); float3 H=normalize(V+Sun.xyz);
    float3 R=reflect(-V,N); R.y=abs(R.y); float3 env=TEnv.SampleLevel(SLin,R,1.5).rgb;
    c=base*(.16*moodAmb()+.62*moodSun()*saturate(dot(N,Sun.xyz))*sh); c=lerp(c,env,fr); c+=float3(1,.9,.72)*moodSun()*pow(saturate(dot(N,H)),420)*9*sh; c+=base*saturate(a.x+a.y)*.8;
  } else if (Mat.z > -2.5) {
    c=lin(TAlb.Sample(SWrap,uv*.5+float2(t*.003,t*.002)).rgb); float3 c2=lin(TAlb.Sample(SWrap,uv*.9-float2(t*.004,0)).rgb); c=lerp(c,c2,.35)*1.15; c*=lerp(moodAmb(),moodSun(),.5)*(.72+.28*shadow(i.wp,float3(0,1,0),i.pos.xy));
  } else {
    float3 n=TNrm.Sample(SWrap,uv).xyz*2-1; float3 N=normalize(float3(n.x,n.z,n.y)); c=lin(TAlb.Sample(SWrap,uv).rgb); c*=float3(.28,.31,.38)*moodAmb()+float3(1,.93,.8)*moodSun()*1.5*saturate(dot(N,Sun.xyz))*shadow(i.wp,float3(0,1,0),i.pos.xy);
  }
  return float4(lerp(c,hz,far*.85),1);
}
float4 meshColor(VOut i) {
  if (Mat.z < -.5) return outside(i);
  if (P.y > 3.5) {          // the mod's own models: uv = metal, roughness; colour alpha-1 = glow
    float3 V=normalize(Cam.xyz-i.wp), N=normalize(i.n); if(dot(N,V)<0)N=-N; float3 alb=lin(i.c.rgb*Color.rgb); float metal=i.uv.x, rough=max(i.uv.y,.05), glow=max(i.c.a-1,0)+Mat.z;
    float nl=saturate(dot(N,Sun.xyz)), nv=saturate(dot(N,V))+1e-4, sh=nl>0?shadow(i.wp,N,i.pos.xy):0; float3 H=normalize(V+Sun.xyz); float nh=saturate(dot(N,H)), a2=pow(rough,4), d=nh*nh*(a2-1)+1;
    float3 f0=lerp(.05,alb,metal), F=F_s(f0,saturate(dot(V,H))); float up=N.y*.5+.5; float3 dir=(alb*(1-metal)*(1-F)+min(a2/(3.14159*d*d)*.25,30)*F)*nl*sh*float3(2.5,2.3,2.0)*moodSun();
    float3 c=dir+alb*(1-metal)*(lerp(float3(.30,.26,.24),float3(.62,.74,.95),up)*.5*lerp(moodAmb(),1,.35)+lamps(i.wp,N)*.28)+TEnv.SampleLevel(SLin,reflect(-V,N),rough*7).rgb*envBRDF(f0,rough,nv)*lerp(.5,1,up); return float4(lerp(c,alb*(1+glow*3),saturate(glow)),1);
  }
  bool wrapT = P.y < 2.5;
  float4 t = wrapT ? TAlb.Sample(SWrap, i.uv) : TAlb.Sample(SAniso, i.uv);
  float3 tint = i.c.rgb*Color.rgb;
  if (P.x < 0.5) {                                 // baked / unlit
    float3 c = lin(saturate(t.rgb))*lin(min(tint,4));
    float sh=1; if (P.z<0.5 && Mat.z<0.5) sh=lerp(0.55,1,shadow(i.wp,float3(0,1,0),i.pos.xy));
    return float4(c*sh*Mat.w, 1);
  }
  float4 m = wrapT ? TMat.Sample(SWrap,i.uv) : TMat.Sample(SAniso,i.uv);
  float rough = clamp(Mat.x>=0?Mat.x:m.r, .06, 1), metal = Mat.y>=0?Mat.y:m.g;
  float3 V = normalize(Cam.xyz-i.wp);
  float3 N = normalize(i.n); if (dot(N,V)<-0.15) N=-N;
  N = perturb(N,i.wp,i.uv,Mat.w,wrapT);
  float3 alb = lin(saturate(t.rgb*tint));
  float nl=saturate(dot(N,Sun.xyz)), nv=saturate(dot(N,V))+1e-4;
  float sh = nl>0 ? shadow(i.wp, normalize(i.n), i.pos.xy) : 0;
  float3 H=normalize(V+Sun.xyz); float nh=saturate(dot(N,H)), vh=saturate(dot(V,H));
  float a=rough*rough, a2=a*a, d=nh*nh*(a2-1)+1, D=a2/(3.14159*d*d);
  float k=(rough+1)*(rough+1)/8, G=1/((nl*(1-k)+k)*(nv*(1-k)+k)*4);
  float3 f0=lerp(.045,alb,metal), F=F_s(f0,vh);
  float3 sunC=float3(1.0,.93,.80)*2.0*moodSun();
  float3 direct=(alb*(1-metal)*(1-F)+min(D*G,40)*F*0.8)*nl*sh*sunC;
  float up=N.y*.5+.5;
  float3 sky=TEnv.SampleLevel(SLin,N,7).rgb;
  float3 amb=lerp(float3(.30,.26,.24),float3(.58,.70,.92),up)*.46*moodAmb()+lamps(i.wp,N);
  float3 R=reflect(-V,N);
  float3 env=TEnv.SampleLevel(SLin,R,rough*7).rgb;
  if (Fx.y>.5 && N.y>.9 && abs(i.wp.y-Opt.z)<0.0035) {
    float2 suv=i.pos.xy*Screen.zw + N.xz*0.03;
    float4 rf=TRefl.SampleLevel(SLin,suv,rough*4); env=lerp(env,rf.rgb,rf.a);
  }
  float3 c = direct + alb*(1-metal)*amb + env*envBRDF(f0,rough,nv)*lerp(.65,1,up);
  c += alb*Mat.z*3;
  return float4(c,1);
}
// a single invalid pixel would spread through the reflection mips and the bloom, so none may leave the shader
float4 psMesh(VOut i) : SV_Target { if (dot(i.n,i.n)<1e-8) i.n=float3(0,1,0); float4 c=meshColor(i); return any(isnan(c))||any(isinf(c)) ? float4(0,0,0,1) : clamp(c,0,60); }
// soft additive particles
float4 psGlow(VOut i):SV_Target { if(Mat.w>1.5){ float2 q=i.uv*2-1; float g=saturate(1-dot(q,q)); return float4(i.c.rgb*g*g*Mat.z,0); } float4 t=TAlb.Sample(SAniso,i.uv); return float4(lin(t.rgb)*lin(i.c.rgb)*Color.rgb*Mat.z,0); }

struct QOut { float4 pos:SV_Position; float2 uv:TEXCOORD0; float4 c:COLOR0; };
QOut vs2D(VIn i){ QOut o; o.pos=float4(i.p.xy,0,1); o.uv=i.uv; o.c=i.c; return o; }
float4 ps2D(QOut i):SV_Target { float4 t=TAlb.Sample(SAniso,i.uv); return float4(t.rgb*i.c.rgb,t.a*i.c.a); }
float4 ps2DWrap(QOut i):SV_Target { float4 t=TAlb.Sample(SWrap,i.uv); return float4(lin(t.rgb*i.c.rgb),1); }
float4 psImg(QOut i):SV_Target { float4 t=TAlb.Sample(SAniso,i.uv); return float4(t.rgb*i.c.rgb,t.a*i.c.a); }
float4 psText(QOut i):SV_Target { float a=TAlb.Sample(SLin,i.uv).a; return float4(i.c.rgb,a*i.c.a); }

SOut vsFS(uint id:SV_VertexID){ SOut o; o.uv=float2((id<<1)&2,id&2); o.pos=float4(o.uv*float2(2,-2)+float2(-1,1),0,1); return o; }

// procedural environment cube
cbuffer Cube : register(b2) { float4 Face; };
float n3(float3 p){ float3 i=floor(p),f=frac(p); f=f*f*(3-2*f); float r=0; [unroll]for(int k=0;k<8;k++){ float3 o=float3(k&1,(k>>1)&1,(k>>2)&1); float3 w=lerp(1-f,f,o); r+=w.x*w.y*w.z*frac(sin(dot(i+o,float3(127.1,311.7,74.7)))*43758.5453);} return r; }
float fbm(float3 p){ float r=0,a=.5; [unroll]for(int i=0;i<6;i++){ r+=a*n3(p); p=p*2.03+7.1; a*=.5;} return r; }
float3 skyColor(float3 d, float t, bool sun){
  float h=saturate(d.y);
  int md=(int)(Mood.x+.5); bool dark=md>=2;
  float3 c=md==0?lerp(float3(.62,.74,.88),float3(.10,.26,.62),pow(h,.55)):md==1?lerp(lerp(float3(1.25,.50,.20),float3(.72,.30,.42),smoothstep(0,.22,h)),float3(.12,.12,.40),pow(h,.6)):md==2?lerp(float3(.07,.11,.26),float3(.008,.014,.06),pow(h,.45)):lerp(float3(.05,.17,.24),float3(.008,.02,.07),pow(h,.45));
  float3 cloudA=md==0?float3(1.25,1.2,1.12):md==1?float3(1.5,.72,.45):float3(.16,.20,.34), cloudB=md==0?float3(.55,.60,.70):md==1?float3(.42,.22,.38):float3(.03,.04,.10);
  if(dark && d.y>0){ float3 g=d*150, id=floor(g), fr=frac(g)-.5; float s=frac(sin(dot(id,float3(127.1,311.7,74.7)))*43758.5453); if(s>.985){ float tw=.65+.35*sin(t*3+s*9000); c+=smoothstep(.32,.0,length(fr))*tw*(s-.985)*90*float3(.85,.92,1.1)*smoothstep(0,.12,d.y); } }
  if(md==3 && d.y>0){ float az=atan2(d.x,d.z); for(int b=0;b<3;b++){ float y0=.16+b*.13+.07*sin(az*(3+b)+t*.12+b*2)+.04*sin(az*9-t*.2+b); float k=(d.y-y0); float a=k<0?exp(k*60):exp(-k*(7+b*2)); float ray=.55+.45*sin(az*46+sin(az*11+t*.3)*5+b*7); c+=lerp(float3(.10,.95,.45),float3(.55,.18,.95),saturate(k*4))*a*ray*(.62-b*.14); } }
  if(d.y>0.01){ float2 q=d.xz/(d.y+.12); float f=fbm(float3(q*1.3,t*.01)); float cl=smoothstep(.46,.78,f); float lit=smoothstep(.4,.9,fbm(float3(q*1.3+Sun.xz*.15,t*.01)));
    c=lerp(c,lerp(cloudA,cloudB,lit),cl*smoothstep(0.01,.2,d.y)*(md==3?.25:md==2?.6:1)); }
  else c=lerp(c,(md==0?float3(.06,.16,.26):md==1?float3(.16,.10,.18):float3(.01,.03,.08)),saturate(-d.y*3));
  if(sun){ float s=saturate(dot(d,normalize(Sun.xyz))); if(dark) c+=float3(.75,.85,1.1)*(smoothstep(.9988,.9991,s)*3+pow(s,60)*.12); else c+=float3(1,.85,.6)*moodSun()*(pow(s,900)*40+pow(s,30)*.35); }
  return c;
}
float4 psCube(SOut i):SV_Target{ float2 q=i.uv*2-1; q.y=-q.y; float3 d; int f=(int)Face.x;
  if(f==0)d=float3(1,q.y,-q.x); else if(f==1)d=float3(-1,q.y,q.x); else if(f==2)d=float3(q.x,1,-q.y); else if(f==3)d=float3(q.x,-1,q.y); else if(f==4)d=float3(q.x,q.y,1); else d=float3(-q.x,q.y,-1);
  return float4(skyColor(normalize(d),0,true),1); }

// post
Texture2D<float> TDepthAny:register(t3); Texture2D TSrc:register(t0); Texture2D TBloom:register(t1); Texture2D<float> TAO:register(t2); Texture2DMS<float> TDepthMS:register(t3); Texture2D<float> TDepth:register(t4);
float3 ok3(float3 c){ return any(isnan(c))||any(isinf(c)) ? 0 : clamp(c,0,60); }
float4 psDown(SOut i):SV_Target{ float2 px; TSrc.GetDimensions(px.x,px.y); px=1/px; float3 c=0; 
  c+=ok3(TSrc.SampleLevel(SLin,i.uv,0).rgb)*4; c+=ok3(TSrc.SampleLevel(SLin,i.uv+px*float2(-1,-1),0).rgb); c+=ok3(TSrc.SampleLevel(SLin,i.uv+px*float2(1,-1),0).rgb); c+=ok3(TSrc.SampleLevel(SLin,i.uv+px*float2(-1,1),0).rgb); c+=ok3(TSrc.SampleLevel(SLin,i.uv+px*float2(1,1),0).rgb); c/=8;
  if(Face.x>.5){ float l=max(c.r,max(c.g,c.b)); c=min(c,30)*saturate((l-1.1)/max(l,1e-3)); } return float4(c,1); }
float4 psUp(SOut i):SV_Target{ float2 px; TSrc.GetDimensions(px.x,px.y); px=1/px; float3 c=0; float w[3]={1,2,1};
  [unroll]for(int y=-1;y<=1;y++)[unroll]for(int x=-1;x<=1;x++) c+=TSrc.SampleLevel(SLin,i.uv+px*float2(x,y),0).rgb*w[x+1]*w[y+1]; return float4(c/16*Face.y,1); }
float psDepthRes(SOut i):SV_Target{ return TDepthMS.Load(int2(i.pos.xy*Face.x),0); }
float psDepth1(SOut i):SV_Target{ return TDepthAny.Load(int3(i.pos.xy*Face.x,0)); }
float3 wpos(float2 uv,float d){ float4 p=mul(float4(uv*float2(2,-2)+float2(-1,1),d,1),InvVP); return p.xyz/p.w; }
float psAO(SOut i):SV_Target{
  float d=TDepth.SampleLevel(SLin,i.uv,0); if(d<=1e-5) return 1; float3 p=wpos(i.uv,d); float3 n=normalize(cross(ddy(p),ddx(p))); if(dot(n,Cam.xyz-p)<0)n=-n;
  float dist=length(Cam.xyz-p), rad=.0075, rs=rad/dist*1.1, o=0, a0=hash12(i.pos.xy)*6.28;
  [unroll]for(int k=0;k<14;k++){ float r=(k+.5)/14.0, th=k*2.4+a0; float2 u=i.uv+float2(cos(th),sin(th)*Screen.x*Screen.w)*r*rs; float3 q=wpos(u,TDepth.SampleLevel(SLin,u,0))-p; float l=length(q)+1e-6; o+=saturate(dot(n,q/l)-.12)*saturate(1-l/rad/1.4); }
  return saturate(1-o/14*2.6); }
float psAOBlur(SOut i):SV_Target{ float2 px=Face.xy; float r=0,w=0,d0=TDepth.SampleLevel(SLin,i.uv,0);
  [unroll]for(int k=-4;k<=4;k++){ float2 u=i.uv+px*k; float d=TDepth.SampleLevel(SLin,u,0); float g=exp(-k*k*.08)*saturate(1-abs(d-d0)/max(d0,1e-6)*60); r+=TAO.SampleLevel(SLin,u,0)*g; w+=g; } return r/max(w,1e-4); }
float3 aces(float3 x){ return saturate((x*(2.51*x+.03))/(x*(2.43*x+.59)+.14)); }
float4 psFinal(SOut i):SV_Target{
  float3 c=ok3(TSrc.SampleLevel(SLin,i.uv,0).rgb); float ao=Fx.z>.5?TAO.SampleLevel(SLin,i.uv,0):1;
  c*=lerp(float3(.25,.2,.22),1,ao);
  c+=TBloom.SampleLevel(SLin,i.uv,0).rgb*.16;
  c*=Opt.x; c=srgb(aces(c));
  float2 v=i.uv*2-1; c*=1-dot(v,v)*.10; float gy=dot(c,float3(.3,.59,.11)); c=saturate(lerp(gy.xxx,c,1.13)); c=lerp(c,c*c*(3-2*c),.22);
  c+=(hash12(i.pos.xy)-.5)/255; 
  return float4(c*Opt.y,1); }
// two eye images into one: 1 red/cyan glasses (Dubois matrices), 2 side by side
float4 psStereo(SOut i):SV_Target{
  if(Face.x>1.5){ bool rt=i.uv.x>=.5; float2 u=float2(rt?i.uv.x*2-1:i.uv.x*2,i.uv.y); return float4(rt?TBloom.SampleLevel(SLin,u,0).rgb:TSrc.SampleLevel(SLin,u,0).rgb,1); }
  float3 a=lin(TSrc.SampleLevel(SLin,i.uv,0).rgb), b=lin(TBloom.SampleLevel(SLin,i.uv,0).rgb);
  float3 c=float3(dot(a,float3(.437,.449,.164)),dot(a,float3(-.062,-.062,-.024)),dot(a,float3(-.048,-.050,-.017)))+float3(dot(b,float3(-.011,-.032,-.007)),dot(b,float3(.377,.761,.009)),dot(b,float3(-.026,-.093,1.234)));
  return float4(srgb(saturate(c)),1); }
// sky background
float4 psSky(SOut i):SV_Target{ float3 a=wpos(i.uv,.5); float3 d=normalize(a-Cam.xyz); 
#ifdef LITE
  return float4(TEnv.SampleLevel(SLin,d,0).rgb,1); }
#else
  return float4(skyColor(d,Cam.w,true),1); }
#endif
