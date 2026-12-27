"""Generate the three editable projects. Run with --replace to overwrite generated files."""
import argparse
import json
import random
from pathlib import Path
from math import sin, cos, tau, degrees, atan2, hypot
import art

ROOT = Path(__file__).resolve().parents[2] / "examples"
WHITE = (1, 1, 1, 1)
DARK = (.048, .06, .13, 1)
SLATE = (.21, .24, .38, 1)
GOLD = (.89, .412, .106, 1)
AQUA = (.064, .75, .88, 1)
IRIS = (.365, .118, .97, 1)
CUBE, SPHERE, PLANE, CYLINDER, MODEL = range(5)
LIT, UNLIT, TOON, PBR = range(4)


def write(path, data):
    path.write_text(json.dumps(data, indent=2, ensure_ascii=False)+'\n')


class Level:
    def __init__(self, project, name, **graphics):
        self.folder = ROOT / project / 'assets'
        self.folder.mkdir(parents=True, exist_ok=True)
        self.scene = dict(format="vaelith.scene",version=1,name=name,graphics=graphics,entities=[])
        write(self.folder.parent/(project+'.vaelith'),dict(format="vaelith.project",version=1,name=project,
              assets="assets",defaultScene="main.scene",width=1280,height=720,vsync=True))

    def add(self, name, pos=(0,0,0), scale=(1,1,1), rot=(0,0,0), parent=0, **components):
        objects = self.scene["entities"]
        uid = len(objects)+1
        transform = dict(position=pos,scale=scale,rotation=rot)
        objects.append(dict(id=uid,name=name,parent=parent,transform=transform,**components))
        return uid

    def mesh(self, name, shape, pos, size, color, shading=LIT, model='', rot=(0,0,0), parent=0,
             material=None, **components):
        surface = dict(shading=shading, color=color, **(material or {}))
        mesh = dict(shape=shape,model=model,material=surface)
        return self.add(name,pos,size,rot,parent,mesh=mesh,**components)

    def label(self, name, text, pos, anchor=(0,0), size=18, **options):
        return self.add(name,ui=dict(text=text,offset=pos,anchor=anchor,fontSize=size,**options))

    def pause_menu(self):
        group = self.add('Pause menu')
        def item(name, typ, y, size, color, text='', action=''):
            self.add(name,parent=group,ui=dict(type=typ,text=text,action=action,anchor=(.5,.5),
                     offset=(-size[0]/2,y), size=size, color=color, pauseOnly=True))
        item('Backdrop',3,-108,(310,216),(.045,.044,.094,.96))
        item('Heading',0,-83,(72,28),WHITE,'Paused')
        item('Continue',2,-33,(244,46),(.40,.27,.87,1),'Resume','resume')
        item('Start over',2,27,(244,46),(.19,.18,.28,1),'Restart','restart')

    def save(self):
        self.pause_menu()
        write(self.folder/'main.scene',self.scene)


def showcase():
    s = Level('Showcase','Celestial Foundry',sky=(.036,.051,.121),ambient=(.24,.235,.35),
              exposure=.98,shadowSize=2048,fxaa=True,bloom=.23,vignette=.27)
    art.stone(s.folder)
    art.ring(s.folder)
    art.crystal(s.folder)
    s.mesh('Sunwing',MODEL,(0,2.63,0),(1.72,)*3,WHITE,LIT,'animated.glb',rot=(0,195,-5),
           animator=dict(clip=0,blendClip=1,blend=.12,speed=.85))
    rings = s.add('Celestial gate',(0,2.52,-.72),rot=(0,18,0))
    for label,r,color,glow in [('Outer arc',2.03,GOLD,1.3),('Filigree',1.87,DARK,0),('Inner arc',1.73,AQUA,2)]:
        s.mesh(label,MODEL,(0,0,0),(r,r,r),color,LIT,'halo.obj',parent=rings,material=dict(emission=glow))
    for i in range(24):
        angle=i*tau/24
        s.mesh(f'Dial {i+1:02}',CUBE,(1.89*sin(angle),1.89*cos(angle),0),(.055,.38 if i%3==0 else .19,.11),
               GOLD,rot=(0,0,-15*i),parent=rings,material=dict(emission=.22))
    dais = s.add('Observatory')
    for name,y,r,h,color in [('Foundation',-.5,9,.63,DARK),('Inlay',-.18,9.12,.084,GOLD),
                              ('Terrace',-.08,8.94,.17,SLATE),('Step',.08,4.2,.16,DARK),
                              ('Plinth',.2,3.8,.12,SLATE),('Lens',.29,3.2,.06,AQUA)]:
        m = dict(emission=.56) if color==AQUA else {}
        if name=='Terrace':
            m.update(texture='basalt.png',normalMap='basalt_normal.png',specularMap='basalt_spec.png',tiling=(3,3))
        s.mesh(name,CYLINDER,(0,y,0),(r,h,r),color,parent=dais,material=m)
    s.mesh('Pool',CYLINDER,(0,.34,0),(3.06,.06,3.06),DARK,PBR,parent=dais,material=dict(metallic=.6,roughness=.21))
    s.mesh('Compass',MODEL,(0,.051,0),(3.85,3.85,.15),GOLD,LIT,'halo.obj',rot=(90,0,0),parent=dais)
    for sign, side in [(-1,'West'),(1,'East')]:
        group=s.add(side+' colonnade')
        for j in range(3):
            x=sign*(3.25+.135*j)
            z=-2.15+1.83*j
            h=2.48-.72*j
            s.mesh('Pillar',CYLINDER,(x,h/2,z),(.68,h,.68),SLATE,PBR,parent=group,
                   material=dict(roughness=.46,metallic=.2))
            for y in [.11,h-.09]:
                s.mesh('Brass trim',CYLINDER,(x,y,z),(.82,.218,.82),GOLD,parent=group)
            s.mesh('Quartz',MODEL,(x,h+.55,z),(.58,.98,.58),IRIS if j!=1 else AQUA,
                   TOON,'quartz.obj',rot=(0,25*j,0),parent=group,material=dict(emission=.24))
        s.mesh('Lantern',SPHERE,(sign*1.7,.45,2.45),(.61,)*3,GOLD,PBR,parent=group,
               material=dict(metallic=.7,roughness=.24))
    s.add('Stardust',(0,.55,0),emitter=dict(rate=24,shape=2,spread=.94,lifetime=2.4,
          startColor=(.24,2.8,3,1),endColor=(.71,.12,1,0),texture='mote.png',startSize=.13,
          velocity=(0,1.33,0),gravity=(0,-.17,0)))
    lights=s.add('Lighting')
    s.add('Key light',(3,5,4),rot=(-48,36,0),parent=lights,light=dict(intensity=1.65,color=(1,.86,.75)))
    s.add('Orbit light',(3.5,1,0),parent=lights,light=dict(type=1,color=(.25,.36,1),intensity=4.5,range=7),
          script=dict(path='orbit.lua'))
    s.add('Rim light',(-3,4,-3),rot=(-30,-136,0),parent=lights,
          light=dict(type=2,color=(.97,.28,.7),intensity=7,range=11,angle=46))
    eye=(3.45,5.95,11.9)
    yaw=degrees(atan2(eye[0],eye[2]))
    pitch=-degrees(atan2(eye[1]-1.74,hypot(eye[0],eye[2])))
    s.add('Camera',eye,rot=(pitch,yaw,0),camera=dict(fov=41))
    write(s.folder/'Ametrine.mat',dict(format='vaelith.material',version=1,material=dict(shading=TOON,color=IRIS,emission=.24)))
    s.save()


def sandbox():
    s=Level('Sandbox','Windward Basin',sky=(.19,.44,.74),ambient=(.29,.34,.43),exposure=.91,
            shadowSize=2048,bloom=.17,fxaa=True)
    art.meadow(s.folder)
    art.rover(s.folder)
    art.cedar(s.folder)
    art.stone(s.folder)
    art.crystal(s.folder)
    art.sound(s.folder)
    s.add('Meadow',(0,-2.5,0),terrain=dict(seed=318,chunkSize=24,distance=4,height=4.1,
                                         frequency=.041,texture='meadow.png',color=(.72,.97,.84)))
    s.mesh('Landing pad',CUBE,(0,-.32,0),(12,.64,13),(.55,.53,.62,1),
           material=dict(texture='basalt.png',normalMap='basalt_normal.png',tiling=(3,3)),
           collider={},body=dict(type=0))
    s.mesh('Player',MODEL,(0,1,2),(1,1,1),WHITE,TOON,'rover.obj',
           body=dict(lockRotation=True),collider=dict(type=2,size=(.8,1.8,.8)),script=dict(path='player.lua'),
           audio=dict(clip='jump.wav',playOnStart=False,volume=.72))
    s.add('Camera',(.8,2.3,5.75),rot=(-10,7,0),camera=dict(fov=65,farClip=160),listener=True,
          audio=dict(clip='drift.wav',loop=True,spatial=False,music=True,volume=.35))
    s.mesh('Spinner',MODEL,(0,1.1,-.77),(1.2,1.55,1.2),AQUA,TOON,'quartz.obj',
           material=dict(emission=.26),collider=dict(size=(.75,1.15,.75)),body=dict(type=2),
           script=dict(path='spin.lua'),emitter=dict(shape=2,rate=42,lifetime=1.8,velocity=(0,1.35,0),
           texture='mote.png',startColor=(.2,2,2.6,.9),endColor=(.38,.2,1,0),spread=.59,startSize=.19))
    props=s.add('Physics props')
    for i in range(8):
        ball=i%2==0
        s.mesh('Ball' if ball else 'Crate',SPHERE if ball else CUBE,(-2.2+(i%3)*1.6 if ball else 2.7,
               1.65+i*.87,-3.6 if ball else -2.6+i*.44),(.87,)*3,GOLD if ball else (.6,.19,.09,1),
               parent=props,collider=dict(type=int(ball)),body=dict(mass=.85,restitution=.7 if ball else .14))
    for sign in (-1,1):
        for i in range(3):
            pos=(sign*(3.7+.2*i),.32+i*.33,-4.75+1.3*i)
            s.mesh('Step',CUBE,pos,(1.42,.64+i*.66,1.32),SLATE,collider={},body=dict(type=0))
    for label,pos,velocity,gravity,spread,rate,start,end,sz1,sz2 in [
        ('Campfire sparks',(-3.7,.7,-2.1),(0,3,0),(0,-3.5,0),.9,22,(4,1,.04,1),(1,.05,0,0),.18,.03),
        ('Smoke',(-3.7,.76,-2.1),(.38,.84,0),(0,0,0),.14,10,(.3,.32,.38,.48),(.3,.3,.32,0),.6,1.7)]:
        s.add(label,pos,emitter=dict(velocity=velocity,gravity=gravity,spread=spread,rate=rate,
              startColor=start,endColor=end,startSize=sz1,endSize=sz2,lifetime=2.4))
    forest=s.add('Cedar grove')
    rng=random.Random(67)
    for i in range(65):
        angle=i*2.39
        radius=rng.uniform(11,53)
        x,z=round(radius*sin(angle)),round(radius*cos(angle))
        size=rng.uniform(.8,2.4)
        y=art.elevation(x,z)
        s.mesh(f'Cedar {i+1:02}',MODEL,(x,y,z),(size,)*3,WHITE,TOON,'cedar.obj',parent=forest)
    s.add('Sun',(3,7,-4),rot=(-51,-31,0),light=dict(intensity=1.45,color=(1,.91,.74)))
    s.add('Firelight',(-3.7,1.4,-2.1),light=dict(type=1,intensity=4,color=(1,.21,.03),range=4))
    s.add('Health frame',ui=dict(type=3,offset=(20,20),size=(226,76),color=(.048,.052,.11,.84)))
    s.label('Status','Third person',(37,32))
    s.add('Health',ui=dict(type=4,offset=(37,65),size=(192,12),color=(.26,.91,.69,1),value=1))
    s.add('Aim',ui=dict(type=1,offset=(-6,-6),anchor=(.5,.5),size=(12,12),image='mote.png'))
    s.add('Hints frame',ui=dict(type=3,anchor=(.5,1),offset=(-295,-65),size=(590,43),color=(.04,.04,.08,.84)))
    s.label('Controls','WASD   Move      Space   Jump      V   Camera      E   Crystal      Esc   Pause',(-276,-53),(.5,1),16)
    s.save()


def two_d():
    s=Level('TwoD','Comet Courier',sky=(.05,.08,.17),toneMapping=False,shadowSize=0,bloom=0,vignette=0)
    art.sprite_art(s.folder)
    s.add('Camera',(0,0,10),camera=dict(orthographic=True,orthoHeight=10))
    s.add('Dusk',(0,0,-3),(20,10,1),sprite=dict(texture='dusk.png',layer=-8))
    s.add('Hero',(-6,-2.5,0),sprite=dict(texture='courier.png',columns=4,fps=6,layer=3),
          body=dict(lockRotation=True,friction=0),collider=dict(size=(.72,.96,1)),script=dict(path='player.lua'))
    s.add('Floor',(0,-4,0),tilemap=dict(texture='tiles.png',width=20,height=2,columns=4,tiles=[1,2]*10+[0]*20),
          collider=dict(size=(20,2,1)))
    for i,(x,y) in enumerate([(-3.3,-2.1),(.1,-.72),(3.6,.6)]):
        s.add('Platform '+str(i+1),(x,y,0),(1,.58,1),tilemap=dict(texture='tiles.png',width=3,height=1,
              columns=4,tiles=[3,3,3]),collider=dict(size=(3,.71,1)))
        s.add('Star '+str(i+1),(x,y+.93,0),sprite=dict(texture='star.png',layer=1),collider=dict(trigger=True,size=(.72,.76,1)))
    for x in [-8.4,8.4]:
        s.add('Boundary',(x,0,0),collider=dict(size=(.3,11,1)))
    s.add('Score back',ui=dict(type=3,offset=(22,21),size=(307,74),color=(.045,.06,.15,.86)))
    s.add('Score icon',ui=dict(type=1,offset=(31,27),image='star.png',size=(36,36)))
    s.label('Score','Stars 0/3',(70,34),size=16)
    s.add('Energy',ui=dict(type=4,offset=(42,68),size=(264,9),color=(1,.75,.19,1),value=0))
    s.label('Controls','A / D    Move      Space    Jump      Esc    Pause',(-168,-38),(.5,1),16)
    s.save()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--replace',action='store_true',help='Overwrite generated example assets and scenes')
    if not parser.parse_args().replace and any(ROOT.glob('*/assets/main.scene')):
        parser.error('Examples exist. Back up edits before running with --replace.')
    showcase()
    sandbox()
    two_d()
