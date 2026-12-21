// Artwork coordinates match the 1344 x 756 layer masks.
uniform sampler2D art,plate,parts,detail;
#ifdef TITAN
uniform sampler2D sphereMap;
#endif
const vec2 size=vec2(1344.,756.);
const vec3 ice=vec3(.48,.8,1.), gold=vec3(1.,.48,.13),green=vec3(.1,1.,.48);
mat2 turn(float a){return mat2(cos(a),sin(a),-sin(a),cos(a));}
float ease(float a,float b,float t){float x=1.-sat((t-a)/(b-a));return 1.-x*x*x;}
vec3 sprite(vec3 bg,vec2 p,int i,float a){
    vec2 st=p/size;
    return mix(bg,texture(art,st).rgb,texture(parts,st)[i]*a);
}
vec3 drawScene(vec2 pixelPos,float f){
    float t=f/30.;
    vec2 p=pixelPos*1.05, st=p/size;
    vec3 finalArt=texture(art,st).rgb;
    vec3 bg=texture(plate,st).rgb;
    vec4 m=texture(parts,st),d=texture(detail,st);
    float title=2.30;
    vec3 tint=ice;
    vec3 c=bg;
#ifdef COPPERMINE
    tint=gold;
    vec2 q=p-vec2(672.,310.);
    float r=length(q),front=800.*(1.-ramp(.02,.92,t));
    c*=ramp(0.,.95,t)*(.32+.68*ramp(1.65,2.4,t));
    c+=green*d.b*gauss((abs(q.x)-front)/34.)*ramp(.93,.79,t);
    vec2 crystal=p+vec2(0,46.*(1.-ease(.75,1.25,t)));
    c=sprite(c,crystal,0,ramp(.75,1.,t));
    c+=gold*spot(q,75.)*gauss((t-1.18)/.27)*.47;
    float delta=1.-pow(sat((t-1.33)/.37),3.);
    for(int i=1;i<=3;i++){
        vec2 off=i==3?vec2(0,210):vec2(i==1?-260.:260.,-42.);
        c=sprite(c,p-off*delta,i,ramp(1.30,1.42,t));
    }
    c+=gold*spot(q,180.)*gauss((t-1.70)/.071);
    c+=green*d.a*gauss((r-260.*ramp(1.76,2.15,t))/15.);
#endif
#ifdef HOLLY
    tint=gold;
    vec2 center=vec2(671.,356.),q=p-center;
    float r=length(q);
    c*=ramp(.12,1.1,t)*(.45+.55*ramp(1.7,2.4,t));
    c+=gold*(spot(q,12.)+.38*spot(q,91.))*ramp(.05,.4,t)*ramp(1.,.48,t);
    for(int i=0;i<3;i++){
        vec2 anchor=i==0?vec2(672.,323.):vec2(i==1?639.:703.,373.);
        float u=t-1.-.07*float(i);
        float k=1.-ease(0.,.45,u);
        c=sprite(c,anchor+turn(.66*k)*(p-anchor)/vec2(1.-.55*k,1.-.7*k),i,ramp(0.,.17,u));
        float a=t-.5-.2*float(i);
        c+=gold*(spot(p-anchor,14.)+.44*spot(p-anchor,51.))*ramp(0.,.11,a)*ramp(2.4,1.45,t);
    }
    c+=gold*(gauss((r-550.*ease(.28,1.28,t))/2.)*.38*ramp(1.34,.71,t)
      +gauss((r-1050.*ease(2.,2.84,t))/20.)*ramp(2.,2.05,t)*ramp(2.8,2.35,t)
      +spot(q,125.)*gauss((t-2.)/.11));
#endif
#ifdef REALITY
    title=2.35;
    vec2 center=vec2(672.,322.),q=p-center;
    float r=length(q);
    c*=ramp(.08,.85,t);
    for(int i=0;i<4;i++){
        float a=.55+.15*float(i);
        vec2 ray=vec2(i<2?-672.:672.,i==0||i==3?-322.:434.);
        vec3 col=i==0?ice:i==1?green:i==2?vec3(1.,.23,.18):gold;
        float k=sat((a-t)/.38);
        vec2 delta=q-ray*k;
        float z=dot(delta,normalize(ray));
        c+=col*(spot(delta,11.)+spot(delta,44.)*.33+gauss(length(delta-z*normalize(ray))/2.)*ramp(0.,7.,z)*ramp(179.,0.,z))*ramp(-.42,-.38,t-a)*ramp(.16,0.,t-a);
    }
    if(t>1.1)for(int i=0;i<6;i++){
        float a=float(i)*1.04719755, start=1.12+.035*float(i);
        vec2 pos=p-vec2(cos(a),sin(a))*300.*(1.-ease(start,1.55,t));
        float id=texture(parts,pos/size).b*255./32.;
        if(abs(id-1.-float(i))<.48)c=mix(c,texture(art,pos/size).rgb,ramp(start,start+.1,t));
    }
    c=sprite(c,center+q/(.45+.55*ease(1.08,1.3,t)),1,ramp(1.08,1.13,t));
    c+=ice*spot(q,78.)*gauss((t-1.02)/.13);
    c+=ice*m.r*gauss((r-214.*ramp(1.48,1.95,t))/15.);
#endif
#ifdef SCARAB
    tint=vec3(.65,.6,1.);
    vec2 center=vec2(672.,318.),q=p-center;
    float rise=ramp(.75,1.30,t);
    vec2 disc=vec2(mix(-90.,672.,ease(.1,.75,t)),mix(600.,318.,rise));
    float r=length(p-disc),radius=mix(46.,205.,rise);
    c*=ramp(.75,1.78,t);
    c+=tint*.77*ramp(radius-4.,radius-13.,r)*ramp(1.3,.78,t);
    c+=tint*(gauss((p.y-646.)/1.2)*.15+gauss((r-radius)/3.)+.34*gauss((r-radius)/19.)+.56*ramp(radius,radius-12.,r))*ramp(1.73,1.12,t);
    c*=1.-m.r*ramp(1.1,1.4,t)*ramp(1.82,1.4,t);
    c=sprite(c,p,0,ramp(1.38,1.68,t));
    float open=ease(1.62,1.95,t)*ramp(2.12,2.05,t);
    for(int i=1;i<=2;i++){
        float s=i==1?-1.:1.;
        vec2 pivot=center+vec2(s*14.,-20.);
        c=sprite(c,pivot+turn(.454*s*open)*(p-pivot-vec2(s*10.,-4.)*open),i,open);
    }
    c+=tint*spot(q,180.)*(.55*gauss((t-1.63)/.09)+.45*gauss((t-2.12)/.055));
#endif
#ifdef TITAN
    title=2.35;
    vec2 q=p-vec2(670.,316.);
    float r=length(q),angle=fract(atan(q.y,q.x)/6.2831853+.25);
    c*=ramp(angle,angle+.026,1.06*ease(.05,1.,t));
    float light=ramp(-.13,.13,1.95*ramp(.6,1.3,t)-.85-dot(q,vec2(.003,.003)));
    c=mix(c,texture(sphereMap,st).rgb*(.06+.94*light),m.r*ramp(.35,.55,t));
    c+=ice*gauss((r-141.)/2.)*ramp(.35,.6,t)*ramp(1.5,.78,t)*.8;
    float orbit=fract(atan(q.y+.38*q.x,q.x)/6.2831853+.51);
    c=mix(c,finalArt,m.g*ramp(orbit,orbit+.05,1.06*ramp(1.45,2.,t)));
    c+=ice*(gauss((r-170.*ramp(1.1,1.45,t))/13.)*m.b*ramp(1.6,1.45,t)+spot(q,178.)*.7*gauss((t-2.)/.092));
#endif
#ifdef WATERNOOSE
    title=2.42;
    tint=green;
    vec2 center=vec2(670.,339.5),q=p-center;
    float r=length(q),front=980.*ease(.3,1.25,t);
    c*=ramp(.3,1.1,t)*(.34+.66*ramp(1.8,2.5,t));
    c+=green*(.55*m.a*gauss((r-front)/28.)+spot(q,14.)*ramp(.1,.45,t)*ramp(1.49,.86,t));
    float k=1.-ease(.55,1.6,t);
    for(int i=0;i<2;i++)
        c=sprite(c,center+turn(k*(i==0?4.2:-3.7))*q/(1.-.38*k),i,ramp(.55,.85,t));
    c*=1.-.84*ramp(222.,198.,r)*ramp(1.65,1.45,t);
    c+=green*m.b*gauss((r-263.*ease(1.78,2.28,t))/16.)+spot(q,140.)*vec3(.83,1.,.85)*gauss((t-1.72)/.123);
#endif
    vec2 text=d.rg;
    float stamp=ease(title,title+.14,t);
    float tag=ramp(title+.25,title+.6,t);
    vec3 clean=mix(finalArt,bg,sat(8.*(text.r+text.g)));
    c=mix(c,clean,ramp(1.94,2.32,t));
    c=mix(c,finalArt,sat(text.r*stamp+text.g*tag));
    c=mix(c,finalArt,ramp(title+.36,title+.6,t));
    float sweep=(t-title-.35)/.55;
    c+=tint*.34*gauss((st.x+.2*st.y+ .16-1.52*sweep)/.045)*ramp(.28,.74,max(c.r,max(c.g,c.b)));
    return c*ramp(0.,.086,t)*ramp(4.99,4.60,t);
}
