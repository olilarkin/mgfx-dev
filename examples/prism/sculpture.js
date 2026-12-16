import * as T from './three.module.min.js';
import {cue,smooth} from './clock.js';

const vertex = `
uniform float b, kick, gate, lift, morph, hue;
uniform int shape, nextShape;
varying vec3 tint;
varying vec2 face;
const float tau=6.2831853;
mat2 rot(float a){float c=cos(a),s=sin(a);return mat2(c,s,-s,c);}
float hash(float n){return fract(sin(n*43.91)*4321.68);}
vec3 form(int k,float u,float v){
    float t=b*.084, s=sin(v), c=cos(v);
    vec2 d=vec2(cos(u),sin(u));

    if(k==0){
        float r=.39+.09*sin(8.*u-t);
        return vec3(d*(1.18+r*c),r*s+.46*sin(3.*u+t));
    }
    if(k==1){
        float a=u*2.;
        vec2 p=vec2(cos(a),sin(a));
        return vec3(p*(1.+.47*cos(3.*u)+.29*c),.62*sin(3.*u)+.29*s);
    }
    if(k==2){
        float a=v*.5-1.57;
        float r=1.27+.24*sin(u*6.+a*4.+t)*cos(a)+.11*sin(a*12.-t);
        return vec3(d*cos(a),sin(a))*r;
    }
    if(k==3){
        float a=u*3.+t;
        float r=1.+.48*cos(2.*u)+.18*c;
        return vec3(r*cos(a),.97*sin(2.*u)+.24*s,r*sin(a));
    }
    if(k==4){
        float a=v+u*2.5+t;
        return vec3(d*(1.08+.68*cos(a)),.3*sin(a)+.44*sin(u*5.+t));
    }
    if(k==5){
        float a=3.*u+.45*sin(v+t);
        return vec3(d*(.93+.47*cos(a)+.28*c),.74*sin(a)+.36*s);
    }
    if(k==6){
        float y=v/3.14159-1.;
        vec3 p=vec3(d*(1.06+.34*cos(4.*u+t)+.17*cos(y*8.)),y*1.14);
        p.xy=rot(y*1.4)*p.xy;
        return p;
    }
    float a=2.*u+t;
    return vec3(d*(1.08+.49*cos(v*2.+a)),.72*s+.25*sin(6.*u-t));
}
void main(){
    float i=float(gl_InstanceID);
    float u=mod(i,192.)/192.*tau, v=floor(i/192.)/36.*tau;
    float h=hash(i+1.), w=hash(i+45.);
    float m=smoothstep(.0,1.,morph*1.35-.35*h);
    vec3 p=mix(form(shape,u,v),form(nextShape,u,v),m);
    float cloud=step(.93,h);
    float wave=.5+.5*cos(u*6.+v*2.-b*1.57);
    float burst=4.*m*(1.-m);
    p*=1.+.073*kick+.05*gate*wave+.15*burst*w;
    p+=vec3(cos(u*31.),sin(v*19.),sin(u*43.+v))*(burst*.27+lift*.13)*w;
    p*=1.+cloud*w*(1.8+.45*sin(b*.3+u));
    p.yz=rot(.61+.55*sin(.089*b)+.17*cos(.17*b))*p.yz;
    p.xz=rot(.051*b+.42*sin(.132*b))*p.xz;
    p.xy=rot(.038*b+.16*sin(.195*b))*p.xy;
    float size=(.042+.016*wave+.009*gate+.006*kick)*(.82+.28*w);
    size*=mix(1.,.33,cloud)*(1.-.44*burst);
    vec3 q=position, N=normal;
    float a=.56+.25*sin(b*.04);
    q.xz=rot(a)*q.xz; N.xz=rot(a)*N.xz;
    q.yz=rot(.54)*q.yz; N.yz=rot(.54)*N.yz;
    gl_Position=projectionMatrix*modelViewMatrix*vec4(p+q*size,1.);
    face=uv;
    float phase=hue+.19*p.y+.094*p.x+.066*sin(v+u*3.-.21*b)+.02*w;
    vec3 col=.5+.5*cos(tau*(phase+vec3(.0,.68,.34)));
    col=pow(col,vec3(2.35));
    float line=pow(wave,9.);
    float light=.24+.81*max(dot(N,normalize(vec3(-.6,.9,.45))),0.)+.14*N.z;
    float depth=clamp(.65+.37*p.z,.22,1.25);
    tint=(col+.012+line*vec3(.21,.25,.33))*(.86+.44*w+line*(.47+gate*.95)+kick*.52)*depth*light;
    tint+=cloud*col*.42;
}`;
const fragment=`
varying vec3 tint;
varying vec2 face;
void main(){
    vec2 d=abs(face-.5);
    float edge=smoothstep(.39,.5,max(d.x,d.y));
    gl_FragColor=vec4(tint*(1.+edge*.35)+edge*.04,1.);
}`;

// A mip pyramid integrates emitted light over progressively larger footprints.
const finish=`
uniform sampler2D source;
uniform float kick,fade,aspect;
varying vec2 st;
vec3 halo(float level, vec2 r){
    return .25*(textureLod(source,st+r,level).rgb+textureLod(source,st-r,level).rgb+
      textureLod(source,st+vec2(r.x,-r.y),level).rgb+textureLod(source,st+vec2(-r.x,r.y),level).rgb);
}
void main(){
    vec2 p=(st-.5)*vec2(aspect,1.);
    vec2 px=1./vec2(textureSize(source,0));
    vec3 c=textureLod(source,st,0.).rgb;
    vec3 glow=.49*halo(2.,px*2.)+.61*halo(4.,px*8.)+.77*halo(6.,px*32.)+.55*halo(7.,px*64.);
    c+=glow*glow*.84+glow*vec3(.76,.67,.95)*(.68+.18*kick);
    c+=vec3(.014,.019,.054)*exp(-3.*dot(p,p));

    float dust=fract(sin(dot(floor(gl_FragCoord.xy),vec2(12.9898,78.233)))*4375.5453);
    c+=.013*(dust-.5);
    gl_FragColor=vec4((1.-exp(-c*1.39))*fade,1.);
}`;
const sequence=[0,5,1,2,4,3,7,6,1,4,2,0,6,3,5,7,2,1,6,4,5,0,3,1,7,2,0,0];
const colors=[.64,.86,.54,.04,.79,.51,.94,.67,.09,.59,.78,.49,.94,.72];

export function sculpture(){
    const renderer=new T.WebGLRenderer();
    document.body.appendChild(renderer.domElement);
    const scene=new T.Scene(), camera=new T.PerspectiveCamera(42,1,.1,80);
    const target=new T.WebGLRenderTarget(1,1,{generateMipmaps:true,minFilter:T.LinearMipmapLinearFilter});
    const uniforms={source:{value:target.texture}};
    for(const k of 'b kick gate fade lift morph hue shape nextShape aspect'.split(' ')) uniforms[k]={value:0};
    const geometry=new T.InstancedBufferGeometry();
    const box=new T.BoxGeometry();
    geometry.index=box.index;
    geometry.attributes=box.attributes;
    geometry.instanceCount=192*36;
    const mesh=new T.Mesh(geometry,new T.ShaderMaterial({uniforms,vertexShader:vertex,fragmentShader:fragment}));
    mesh.frustumCulled=false;
    scene.add(mesh);
    const screen=new T.Scene(), ortho=new T.OrthographicCamera(-1,1,1,-1,0,2);
    screen.add(new T.Mesh(new T.PlaneGeometry(2,2),new T.ShaderMaterial({uniforms,
        vertexShader:'varying vec2 st; void main(){st=uv;gl_Position=vec4(position.xy,0.,1.);}',
        fragmentShader:finish})));
    function resize(){
        const w=innerWidth,h=innerHeight;
        uniforms.aspect.value=camera.aspect=w/h;
        camera.updateProjectionMatrix();
        renderer.setSize(w,h);
        target.setSize(w,h);
    }
    window.addEventListener('resize',resize);
    resize();
    return b=>{
        const {kick,gate,fade,drive,lift}=cue(b);
        const j=Math.floor(b/16), f=b%16, m=smooth((f-11)/5);
        const h=colors[j%colors.length],delta=colors[(j+1)%colors.length]-h;
        const values={b,fade,lift,shape:sequence[j],nextShape:sequence[j+1],morph:m,
            hue:h+m*(delta-Math.round(delta))+.058*Math.sin(b*.22),
            kick:+kick*Math.exp(-7*(b%1)),gate:gate*Math.exp(-3*(b*4%1))*drive};
        for(const k in values) uniforms[k].value=values[k];
        camera.position.z=(5.69+.38*Math.cos(b*.095)-.34*lift-.15*values.kick)*Math.max(1,1.32/camera.aspect);
        renderer.setRenderTarget(target);
        renderer.render(scene,camera);
        renderer.setRenderTarget(null);
        renderer.render(screen,ortho);
    };
}
