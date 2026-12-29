#include "engine/assets/Model.hpp"
#include "engine/platform/Window.hpp"
#include "engine/renderer/Program.hpp"
#include "engine/renderer/Renderer.hpp"
#include <GLFW/glfw3.h>
#include <glm/gtc/matrix_transform.hpp>
#include <stb_image_write.h>
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <random>
#include <stdexcept>
#include <thread>

using namespace vaelith;
namespace {
const fs::path showcase=resourceRoot()/"examples/Showcase/assets";

void require(bool condition,const char* message){
    if(!condition) throw std::runtime_error(message);
}
struct Scratch {
    fs::path path=fs::current_path()/".local"/("graphics-"+std::to_string(std::random_device{}()));
    Scratch(){require(fs::create_directories(path),"Graphics test scratch path collision");}
    ~Scratch(){std::error_code ec;fs::remove_all(path,ec);}
};
struct Image {
    int width,height;
    std::vector<unsigned char> data;
    explicit Image(const RenderTarget& target):width(target.width()),height(target.height()),data(4*width*height){
        glGetTextureImage(target.texture(),0,GL_RGBA,GL_UNSIGNED_BYTE,GLsizei(data.size()),data.data());
    }
    int channel(int x,int y,int c) const{return data.at(((height-1-y)*width+x)*4+c);}
    int difference(const Image& b,int tolerance=3) const{
        require(width==b.width && height==b.height,"Image sizes differ");
        int count=0;
        for(std::size_t i=0;i<data.size();i+=4)
            for(int c=0;c<3;++c) if(std::abs(int(data[i+c])-int(b.data[i+c]))>tolerance){
                ++count;
                break;
            }
        return count;
    }
    int differenceIn(const Image& b,int x0,int y0,int x1,int y1,int tolerance=3) const{
        require(width==b.width && height==b.height,"Image sizes differ");
        x0=std::clamp(x0,0,width);x1=std::clamp(x1,0,width);
        y0=std::clamp(y0,0,height);y1=std::clamp(y1,0,height);
        int count=0;
        for(int y=y0;y<y1;++y)
            for(int x=x0;x<x1;++x){
                std::size_t i=(std::size_t(y)*width+x)*4;
                for(int c=0;c<3;++c) if(std::abs(int(data[i+c])-int(b.data[i+c]))>tolerance){
                    ++count;
                    break;
                }
            }
        return count;
    }
    void capture(const char* name) const{
        const char* dir=std::getenv("VAELITH_GRAPHICS_CAPTURE_DIR");
        if(!dir || !*dir) return;
        fs::create_directories(dir);
        auto file=fs::path(dir)/name;
        auto* top=data.data()+std::size_t(height-1)*width*4;
        require(stbi_write_png(file.string().c_str(),width,height,4,top,-width*4)!=0,"Cannot save graphics capture");
    }
};
View ortho(){
    const glm::vec3 eye(0,0,4);
    return {glm::lookAt(eye,glm::vec3(0),glm::vec3(0,1,0)),glm::ortho(-2.f,2.f,-1.f,1.f,0.1f,30.f),eye};
}
View perspective(glm::vec3 eye,float aspect){
    return {glm::lookAt(eye,glm::vec3(0),glm::vec3(0,1,0)),
        glm::perspective(glm::radians(50.f),aspect,0.1f,100.f),eye};
}
Scene flatScene(){
    Scene scene;
    scene.graphics.toneMapping=false;
    scene.graphics.sky=glm::vec3(0);
    scene.graphics.bloom=scene.graphics.vignette=0;
    scene.graphics.shadowSize=0;
    scene.graphics.gamma=1;
    return scene;
}
void primitives(){
    for(const auto& mesh:{makeCube(),makePlane(),makeCylinder(),makeSphere(),makeQuad()}){
        require(!mesh.indices.empty() && mesh.indices.size()%3==0,"Primitive index count");
        for(std::size_t i=0;i<mesh.indices.size();i+=3){
            const auto& a=mesh.vertices.at(mesh.indices[i]);
            const auto& b=mesh.vertices.at(mesh.indices[i+1]);
            const auto& c=mesh.vertices.at(mesh.indices[i+2]);
            const auto normal=glm::cross(b.position-a.position,c.position-a.position);
            require(glm::dot(normal,a.normal+b.normal+c.normal)>0,"Primitive winding/normal mismatch");
        }
    }
}

void batches(Renderer& renderer,RenderTarget& target){
    target.resize(400,200);
    auto scene=flatScene();
    scene.nextId=(1ull<<44)+7;
    auto& left=scene.create();
    left.transform.position.x=-1;
    left.mesh.emplace().material.shading=Shading::Unlit;
    left.mesh->material.color={1,0,0,1};
    auto& right=scene.create();
    right.mesh=left.mesh;
    right.transform.position.x=1;
    right.mesh->material.color={0,1,0,1};
    auto& far=scene.create();
    far.transform.position.x=1234;
    far.mesh.emplace();
    auto stats=renderer.render(target,scene,ortho());
    require(stats.draws==2 && stats.triangles==25,"Expected two cube instances in one call plus a post pass");
    require(stats.culled==1,"Off-camera cube was not culled");
    require(target.pick(100,100)==left.id && target.pick(300,100)==right.id,"64-bit ID readback");
    require(!target.pick(200,100) && !target.pick(-1,0) && !target.pick(400,200),"Invalid pick");
    const auto lit=Image(target);
    require(lit.channel(100,100,0)>250 && lit.channel(300,100,1)>250,"Instance colors");
    right.transform.scale.x=-1;
    renderer.render(target,scene,ortho());
    require(target.pick(300,100)==right.id,"Negative scale winding");
    RenderOptions options;
    options.selected=left.id;
    renderer.render(target,scene,ortho(),options);
    require(Image(target).difference(lit)>250,"Missing selection outline");
    options.wireframe=true;
    renderer.render(target,scene,ortho(),options);
    require(Image(target).difference(lit)>10000,"Wireframe unchanged");
    target.resize(640,320);
    renderer.render(target,scene,ortho());
    require(target.pick(160,160)==left.id && target.pick(480,160)==right.id,"Resize corrupted picking");
    target.resize(0,0);
    require(target.width()==1 && target.height()==1,"Minimized target size");
    renderer.render(target,scene,ortho());
}

void lighting(Renderer& renderer,RenderTarget& target){
    renderer.setAssets(showcase);
    target.resize(640,360);
    Scene scene;
    auto& ground=scene.create();
    ground.mesh.emplace().shape=Shape::Plane;
    ground.transform={{0,-.55f,0},{0,0,0},{11,1,11}};
    auto& sphere=scene.create();
    sphere.mesh.emplace().shape=Shape::Sphere;
    sphere.mesh->material.shading=Shading::PBR;
    sphere.mesh->material.metallic=0.6f;
    sphere.mesh->material.color={0.45f,0.17f,0.75f,1};
    sphere.collider.emplace().type=ColliderType::Sphere;
    auto& cylinder=scene.create();
    cylinder.transform.position.x=-1.5f;
    cylinder.mesh.emplace().shape=Shape::Cylinder;
    cylinder.mesh->material.color={0.17f,0.73f,0.85f,1};
    cylinder.mesh->material.shading=Shading::Toon;
    cylinder.collider.emplace().type=ColliderType::Capsule;
    auto& cube=scene.create();
    cube.transform.position.x=1.5f;
    cube.mesh.emplace().material.texture="basalt.png";
    cube.mesh->material.tiling={2,2};
    cube.collider.emplace();
    auto& sun=scene.create();
    sun.light.emplace();
    sun.transform.rotation={-55,-38,0};
    sun.transform.position={0,1.15f,0};
    const auto view=perspective({3,3,6},640.f/360.f);
    auto frame=[&]{renderer.render(target,scene,view);return Image(target);};
    scene.graphics.shadowSize=0;
    const auto unshadowed=frame();
    scene.graphics.shadowSize=1024;
    auto shaded=frame();
    require(shaded.difference(unshadowed)>150,"Directional shadow pass changed no pixels");
    auto& point=scene.create();
    point.light.emplace().type=LightType::Point;
    point.light->color={1,.08f,.1f};
    point.transform.position={-1,1,1};
    const auto local=frame();
    require(local.difference(shaded)>100,"Point light changed no pixels");
    point.light->type=LightType::Spot;
    point.transform.rotation={-55,0,0};
    auto spot=frame();
    require(spot.difference(local)>100,"Spotlight cutoff changed no pixels");
    cube.mesh->material.normalMap="basalt_normal.png";
    cube.mesh->material.specularMap="basalt_spec.png";
    require(frame().difference(spot,0)>20,"Normal and specular maps had no effect");
    cylinder.mesh->material.emission=3;
    scene.graphics.bloom=0;
    auto base=frame();
    scene.graphics.bloom=.6f;
    auto bloom=frame();
    require(bloom.difference(base)>100,"Bloom changed no pixels");
    scene.graphics.fxaa=true;
    auto smooth=frame();
    require(smooth.difference(bloom,0)>25,"FXAA had no effect");
    smooth.capture("materials.png");
    scene.graphics.exposure=.5f;
    scene.graphics.gamma=1.75f;
    scene.graphics.vignette=.75f;
    require(frame().difference(smooth)>5000,"Exposure, gamma and vignette");
    RenderOptions options;
    options.bounds=options.markers=options.grid=options.colliders=true;
    options.selected=point.id;
    auto stats=renderer.render(target,scene,view,options);
    require(stats.assets>=3 && stats.draws>10,"Diagnostic passes missing");
    Image(target).capture("diagnostics.png");
}

void sprites(Renderer& renderer,RenderTarget& target,const fs::path& path){
    constexpr unsigned char pixels[]={255,0,0,255,0,255,0,255,0,0,255,255,255,255,255,0};
    auto file=path/"sheet.png";
    require(stbi_write_png(file.string().c_str(),2,2,4,pixels,8)!=0,"PNG creation");
    require(stbi_write_jpg((path/"preview.jpg").string().c_str(),2,2,4,pixels,92)!=0,"JPEG creation");
    renderer.setAssets(path);
    auto sheet=renderer.texture("sheet.png");
    require(sheet==renderer.texture("sheet.png") && sheet!=renderer.texture("preview.jpg"),"Texture caching");
    target.resize(400,200);
    auto scene=flatScene();
    auto& e=scene.create();
    e.tilemap.emplace()=Tilemap{"sheet.png",2,2,2,2,-1,{0,1,2,-1}};
    auto& player=scene.create();
    player.transform.position={-.5f,.5f,0};
    auto& sprite=player.sprite.emplace();
    sprite.texture="sheet.png";
    sprite.columns=sprite.rows=2;
    sprite.frame=1;
    sprite.color.a=.5f;
    const auto stats=renderer.render(target,scene,ortho());
    require(stats.assets==2,"Image imports");
    require(target.pick(150,50)==player.id && target.pick(250,50)==e.id &&
        target.pick(150,150)==e.id && target.pick(250,150)==0,"Top-left tile origin or sprite layers");
    const auto image=Image(target);
    require(std::abs(image.channel(150,50,0)-128)<=2 && std::abs(image.channel(150,50,1)-128)<=2,
        "Expected alpha blending against red tile");
    require(image.channel(250,50,1)>250 && image.channel(150,150,2)>250,"Sheet frame ordering");
    sprite.frame=3;
    renderer.render(target,scene,ortho());
    require(target.pick(150,50)==e.id,"Transparent sprite blocked picking");
    Particle p{{.5f,-.5f,.1f},{.4f,.9f,.2f,1},.9f,{}};
    RenderOptions options;
    options.particles=std::span(&p,1);
    renderer.render(target,scene,ortho(),options);
    require(Image(target).channel(250,150,1)>180 && target.pick(250,150)==0,"Billboard particle");
    p.texture="sheet.png";
    renderer.render(target,scene,ortho(),options);
    require(Image(target).channel(250,150,1)<180,"Particle texture");
    unsigned char green[]{0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255};
    require(stbi_write_png(file.string().c_str(),2,2,4,green,8)!=0,"Replace atlas");
    renderer.reload();
    renderer.render(target,scene,ortho());
    require(renderer.texture("sheet.png")==sheet && Image(target).channel(150,150,1)>250,"Texture hot reload");
}

void importFiles(Renderer& renderer,RenderTarget& target,const fs::path& path){
    auto obj=loadModel(showcase,"quartz.obj");
    require(!obj.parts.empty() && obj.parts[0].geometry.indices.size()>=30,"OBJ triangulation");
    require(std::abs(obj.parts[0].material.color.r-.88f)<.001f,"OBJ material library");
    constexpr float positions[]{-.75f,-.5f,0,.75f,-.5f,0,0,.75f,0};
    writeText(path/"triangle.bin",std::string(reinterpret_cast<const char*>(positions),sizeof(positions)));
    writeText(path/"triangle.gltf",R"({
        "asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],
        "nodes":[{"mesh":0}],"meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],
        "buffers":[{"uri":"triangle.bin","byteLength":36}],
        "bufferViews":[{"buffer":0,"byteLength":36,"target":34962}],
        "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3",
                     "min":[-0.75,-0.5,0],"max":[0.75,0.75,0]}]})");
    const auto gltf=loadModel(path,"triangle.gltf");
    require(gltf.parts.size()==1 && gltf.parts[0].geometry.indices.size()==3,"glTF external buffer");
    auto scene=flatScene();
    auto& triangle=scene.create();
    triangle.mesh.emplace().shape=Shape::Model;
    triangle.mesh->model="triangle.gltf";
    triangle.mesh->material.shading=Shading::Unlit;
    renderer.setAssets(path);
    renderer.render(target,scene,ortho());
    require(target.pick(target.width()/2,target.height()/2)==triangle.id,"glTF did not render");
    bool rejected=false;
    try{(void)loadModel(path,"../outside.glb");}
    catch(const std::exception&){rejected=true;}
    require(rejected,"Model path escaped project");
}

void animation(Renderer& renderer,RenderTarget& target){
    const auto bird=loadModel(showcase,"animated.glb");
    require(!bird.parts.empty() && bird.parts[0].joints.size()>=6,"GLB joint count");
    require(bird.skeleton.clips.size()==2 && !bird.images.empty(),"GLB clips and embedded PNG");
    require(std::abs(bird.skeleton.clips[0].duration-1.2)<.01,"Clip time units");
    for(const auto& v:bird.parts[0].geometry.vertices)
        require(std::abs(glm::dot(v.weights,glm::vec4(1))-1.0f)<1e-4f,"Unnormalized skin weights");
    Scene scene;
    scene.graphics.sky={.012f,.02f,.06f};
    auto& swift=scene.create("Clockwork swift");
    swift.mesh.emplace().shape=Shape::Model;
    swift.mesh->model="animated.glb";
    auto& anim=swift.animator.emplace();
    auto& key=scene.create("Key");
    key.light.emplace().intensity=1.6f;
    key.transform.rotation={-56,-27,0};
    renderer.setAssets(showcase);
    auto [low,high]=renderer.modelBounds("animated.glb");
    require(low.x < -1 && high.x>1 && high.z-low.z>1,"Cached model rest bounds");
    const auto clips=renderer.animationClips("animated.glb");
    require(clips.size()==2 && clips[0].first=="Flight" && clips[1].second>3,"Clip metadata");
    target.resize(640,400);
    const auto view=perspective({.47f,1.08f,-1.69f},640.f/400.f);
    auto frame=[&](float t){
        anim.time=t;
        auto stats=renderer.render(target,scene,view);
        require(stats.assets==2 && stats.triangles>=154,"GLB and embedded material upload");
        return Image(target);
    };
    auto up=frame(.3f);
    auto down=frame(.9f);
    int changed=up.difference(down);
    require(changed>6000,"Skinning did not visibly deform the bird");
    require(frame(1.5f).difference(up)<100,"Loop did not return to same pose");
    anim.loop=false;
    require(frame(3.0f).difference(frame(1.2f))<100,"Non-looping clip did not hold final pose");
    anim.blendClip=1;
    anim.blend=1;
    auto glide=frame(.3f);
    anim.blend=.5f;
    auto mixed=frame(.3f);
    require(mixed.difference(up)>1000 && mixed.difference(glide)>1000,"Clip blending produced no intermediate pose");
    up.capture("swift-up.png");
    down.capture("swift-down.png");
    mixed.capture("swift-blend.png");
    std::cout<<"Skinned GLB changed "<<changed<<" of "<<target.width()*target.height()<<" pixels\n";
}

void terrain(Renderer& renderer,RenderTarget& target){
    auto scene=flatScene();
    scene.graphics.ambient=glm::vec3(1);
    auto& entity=scene.create();
    auto& settings=entity.terrain.emplace();
    settings.distance=1;
    settings.height=0;
    settings.chunkSize=8;
    const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(4);
    auto view=perspective({2,3,4},1.6f);
    do{
        renderer.render(target,scene,view);
        if(target.pick(target.width()/2,target.height()/2)==entity.id) break;
        std::this_thread::yield();
    }while(std::chrono::steady_clock::now()<until);
    require(target.pick(target.width()/2,target.height()/2)==entity.id,"No streamed terrain at camera center");
    scene.destroy(entity.id);
    renderer.render(target,scene,view);
    require(target.pick(target.width()/2,target.height()/2)==0,"Terrain survived entity deletion");
}

void solid(const fs::path& file,int w,int h,unsigned char r,unsigned char g,unsigned char b,unsigned char a){
    std::vector<unsigned char> pixels(std::size_t(w)*h*4);
    for(std::size_t i=0;i<std::size_t(w)*h*4;i+=4){
        pixels[i]=r;pixels[i+1]=g;pixels[i+2]=b;pixels[i+3]=a;
    }
    require(stbi_write_png(file.string().c_str(),w,h,4,pixels.data(),w*4)!=0,"Cannot write test texture");
}
void advanced(Renderer& renderer,RenderTarget& target,const fs::path& path){
    solid(path/"ao_white.png",4,4,255,255,255,255);
    solid(path/"ao_black.png",4,4,0,0,0,255);
    solid(path/"emit_green.png",4,4,0,255,0,255);
    {
        const int w=64,h=32;
        std::vector<unsigned char> pixels(std::size_t(w)*h*4);
        for(int y=0;y<h;++y)
            for(int x=0;x<w;++x){
                auto i=(std::size_t(y)*w+x)*4;
                const bool top=y<h/2;
                pixels[i]=top?40:230;pixels[i+1]=top?110:150;pixels[i+2]=top?230:70;pixels[i+3]=255;
            }
        require(stbi_write_png((path/"sky.png").string().c_str(),w,h,4,pixels.data(),w*4)!=0,"Cannot write skybox");
    }
    renderer.setAssets(path);
    target.resize(480,270);
    Scene scene;
    scene.graphics.toneMapping=true;
    scene.graphics.sky={0.05f,0.07f,0.11f};
    scene.graphics.ambient={0.55f,0.55f,0.55f};
    scene.graphics.bloom=scene.graphics.vignette=0;
    scene.graphics.fxaa=false;
    scene.graphics.shadowSize=0;
    scene.graphics.fogDensity=0;
    scene.graphics.objectCullDistance=0;
    auto& cube=scene.create("Cube");
    cube.transform.position={0,0.5f,0};
    cube.mesh.emplace().material.shading=Shading::PBR;
    cube.mesh->material.color={0.8f,0.72f,0.64f,1};
    cube.mesh->material.roughness=0.65f;
    cube.mesh->material.metallic=0.1f;
    auto& plane=scene.create("Ground");
    plane.mesh.emplace().shape=Shape::Plane;
    plane.transform.position={0,-0.5f,0};
    plane.transform.scale={10,1,10};
    plane.mesh->material.shading=Shading::PBR;
    plane.mesh->material.color={0.3f,0.34f,0.38f,1};
    auto& sun=scene.create("Sun");
    sun.light.emplace();
    sun.light->shadows=true;
    sun.transform.rotation={-52,-32,0};
    sun.transform.position={0,2,0};
    const auto view=perspective({3,3,6},480.f/270.f);
    auto frame=[&]{renderer.render(target,scene,view);return Image(target);};

    // Ambient occlusion texture darkens environment lighting on the cube only.
    cube.mesh->material.occlusionMap="ao_white.png";
    const auto aoWhite=frame();
    cube.mesh->material.occlusionMap="ao_black.png";
    const auto aoBlack=frame();
    require(aoWhite.difference(aoBlack)>100,"AO texture did not darken ambient light");
    cube.mesh->material.occlusionMap.clear();

    // Emissive colour and emissive texture both feed HDR emission.
    cube.mesh->material.emissiveColor={0.9f,0.1f,0.2f};
    cube.mesh->material.emission=2.5f;
    const auto emissiveColor=frame();
    cube.mesh->material.emissiveColor={0,0,0};
    const auto noEmissive=frame();
    require(emissiveColor.difference(noEmissive)>100,"Emissive colour changed no pixels");
    cube.mesh->material.emissiveColor={1,1,1};
    cube.mesh->material.emissiveMap="emit_green.png";
    const auto emissiveMap=frame();
    require(emissiveMap.difference(emissiveColor)>100,"Emissive texture changed no pixels");
    cube.mesh->material.emissiveMap.clear();
    cube.mesh->material.emissiveColor={0,0,0};
    cube.mesh->material.emission=0;

    // Equirectangular skybox fills the background and contributes environment light.
    scene.graphics.skybox="sky.png";
    const auto sky=frame();
    scene.graphics.skybox.clear();
    const auto plainSky=frame();
    require(sky.differenceIn(plainSky,0,0,120,60)>500,"Skybox did not affect background");
    require(sky.differenceIn(plainSky,190,70,290,200)>50,"Environment map did not affect objects");

    // SSAO darkens creases between the cube and the ground.
    scene.graphics.ssao=false;
    const auto ssaoOff=frame();
    scene.graphics.ssao=true;
    scene.graphics.ssaoRadius=1.5f;
    scene.graphics.ssaoStrength=1.0f;
    const auto ssaoOn=frame();
    require(ssaoOff.differenceIn(ssaoOn,100,40,400,240)>100,"SSAO pass changed no pixels");
    scene.graphics.ssao=false;

    // Linear distance fog blends surfaces toward the configured colour.
    const auto clear=frame();
    scene.graphics.fogStart=0;
    scene.graphics.fogDensity=0.09f;
    scene.graphics.fogColor={1,0.1f,0.1f};
    const auto foggy=frame();
    require(clear.differenceIn(foggy,30,30,450,240)>500,"Fog changed almost no pixels");
    scene.graphics.fogDensity=0;

    // Per-object distance culling removes the cube when the budget is too small.
    int cx=240,cy=125;
    bool sampled=false;
    for(int y=80;y<190 && !sampled;y+=4)
        for(int x=160;x<340 && !sampled;x+=4)
            if(target.pick(x,y)==cube.id){cx=x;cy=y;sampled=true;}
    require(sampled,"Cube not pickable");
    scene.graphics.objectCullDistance=1.0f;
    const auto cullStats = renderer.render(target, scene, view);
    require(cullStats.culled > 0, "Distance culling did not count the cube");
    // The ground can still cover this pixel after the cube is removed.
    require(target.pick(cx,cy) != cube.id, "Object cull distance kept distant cube");
    scene.graphics.objectCullDistance=0;
    frame();
    require(target.pick(cx,cy)==cube.id,"Resetting cull distance did not restore cube");

    // Shadow cascades and bounded shadow distance.
    scene.graphics.shadowSize=0;
    const auto unshadowed=frame();
    scene.graphics.shadowSize=1024;
    scene.graphics.shadowCascades=4;
    scene.graphics.shadowDistance=80;
    const auto cascaded=frame();
    require(cascaded.difference(unshadowed)>100,"Four-cascade shadows changed no pixels");
    scene.graphics.shadowCascades=1;
    const auto single=frame();
    require(single.difference(unshadowed)>100,"Single cascade shadows changed no pixels");
    scene.graphics.shadowCascades=4;
    scene.graphics.shadowDistance=2;
    const auto shortRange=frame();
    require(shortRange.differenceIn(cascaded,80,60,400,230)>30,"Shadow distance did not cut distant shadows");
    scene.graphics.shadowDistance=80;
    const auto full=frame();
    full.capture("advanced.png");

    // Terrain material layers and deterministic scatter render through the chunk path.
    Scene landscape;
    landscape.graphics.toneMapping=false;
    landscape.graphics.bloom=0;
    landscape.graphics.shadowSize=0;
    landscape.graphics.ambient=glm::vec3(1);
    auto& ground=landscape.create("Terrain");
    auto& terrain=ground.terrain.emplace();
    terrain.chunkSize=16;
    terrain.distance=1;
    terrain.height=0;
    terrain.color={0.2f,0.6f,0.2f};
    terrain.layer1Texture="ao_white.png";
    terrain.layer1Color={1,0,0};
    fs::copy_file(resourceRoot()/"examples/Showcase/assets/quartz.obj", path/"quartz.obj");
    terrain.scatterDensity=2;
    terrain.scatterScale=0.4f;
    const auto eye=glm::vec3(0,4,6);
    const auto terrainView=View{glm::lookAt(eye,glm::vec3(0,0,0),glm::vec3(0,1,0)),
        glm::perspective(glm::radians(55.f),480.f/270.f,0.1f,100.f),eye};
    auto settle = [&](std::uint64_t minimumTriangles) {
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(4);
        RenderStats best{};
        do {
            auto stats = renderer.render(target, landscape, terrainView);
            if (target.pick(240,180) == ground.id && stats.triangles > best.triangles)
                best = stats;
            // A radius of one streams nine chunks, including those outside the frustum.
            const int diameter = terrain.distance * 2 + 1;
            if (stats.draws + stats.culled >= diameter * diameter + 1 && best.triangles >= minimumTriangles)
                return best;
            std::this_thread::yield();
        } while (std::chrono::steady_clock::now() < until);
        throw std::runtime_error("Terrain did not stream: " + std::to_string(best.triangles));
    };
    auto plain = settle(1);
    terrain.scatterModel = "quartz.obj";
    auto scattered = settle(plain.triangles + 31);
    require(scattered.triangles > plain.triangles + 30, "Terrain scatter did not add rendered instances");
}

void shaderRecovery(const fs::path& scratch){
    auto folder=scratch/"shaders";
    fs::copy(resourceRoot()/"shaders",folder,fs::copy_options::recursive);
    gl::ShaderLibrary library(folder);
    auto* previous=&library.get();
    const auto original=readText(folder/"surface.frag");
    writeText(folder/"surface.frag","#version 460 core\nthis is not valid GLSL\n");
    std::cout<<"Checking an intentional shader failure and recovery in a scratch directory.\n";
    library.update(true);
    require(&library.get()==previous,"Broken shader replaced the working program");
    bool logged=false;
    for(const auto& m:messages())
        if(m.level==Level::Error && m.text.find("Shader compile failed in surface.frag")!=std::string::npos)
            logged=true;
    require(logged,"No shader compiler diagnostic");
    writeText(folder/"surface.frag",original);
    library.update(true);
    require(&library.get()!=previous,"Repaired shader failed to reload");
}
}

int main() try{
    Scratch scratch;
    primitives();
    Window window("Vaelith graphics test",640,360,true,false);
    GLuint color=0,diffuse=0;
    {
        Renderer renderer;
        RenderTarget target;
        batches(renderer,target);
        lighting(renderer,target);
        sprites(renderer,target,scratch.path);
        importFiles(renderer,target,scratch.path);
        animation(renderer,target);
        terrain(renderer,target);
        advanced(renderer,target,scratch.path);
        renderer.setAssets(showcase);
        glfwSetWindowSize(window.handle(),512,320);
        window.poll();
        auto size=window.size();
        require(size.x>0 && size.y>0,"Window resize failed");
        target.resize(size.x,size.y);
        Scene scene;
        scene.create().mesh.emplace();
        scene.create().light.emplace();
        RenderStats stats;
        auto view=perspective({2,2,4},float(size.x)/size.y);
        for(int i=0;i<12;++i){
            stats=renderer.render(target,scene,view);
            target.present(size.x,size.y);
            glFinish(); // Only in this test so the asynchronous timer has a completed query.
        }
        GLint bits=0;
        glGetQueryiv(GL_TIME_ELAPSED,GL_QUERY_COUNTER_BITS,&bits);
        if(bits>0) require(stats.gpuMs>0,"GPU query returned no result");
        std::cout<<"OpenGL timer "<<stats.gpuMs<<" ms, "<<stats.draws<<" draws, "<<stats.triangles<<" triangles\n";
        color=target.texture();
        diffuse=renderer.texture("basalt.png");
        require(glIsTexture(color) && glIsTexture(diffuse),"Texture allocation");
    }
    require(!glIsTexture(color) && !glIsTexture(diffuse),"GL texture leaked after owner destruction");
    require(glGetError()==GL_NO_ERROR,"OpenGL error");
    for(const auto& m:messages())
        require(m.level!=Level::Error && m.text.find("undefined behavior")==std::string::npos,
            "Unexpected diagnostic in renderer");
    shaderRecovery(scratch.path);
    require(glGetError()==GL_NO_ERROR,"Shader failure corrupted GL state");
    std::cout<<"Graphics tests passed\n";
    return 0;
}catch(const std::exception& e){std::cerr<<"Graphics test failed: "<<e.what()<<'\n';return 1;}
