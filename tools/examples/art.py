"""Small original game assets. All textures, meshes and sounds use only the standard library."""
import math
import random
import struct
import wave
import zlib
from math import cos, sin, tau, pi, hypot, exp


def png(path, width, height, color):
    def block(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag+data))

    raw = bytearray()
    for y in range(height):
        raw.append(0)
        for x in range(width):
            p = color(x, y)
            raw.extend(max(0, min(255, round(v))) for v in p)
            if len(p) == 3:
                raw.append(255)
    header = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + block(b"IHDR", header) +
                     block(b"IDAT", zlib.compress(raw, 9)) + block(b"IEND", b""))


def mix(a, b, t):
    t = min(1, max(0, t))
    return tuple(x + (y-x)*t for x, y in zip(a, b))


def sprite_art(folder):
    rng = random.Random(475)
    stars = {(rng.randrange(640), rng.randrange(200)): rng.randrange(100, 255) for _ in range(500)}
    # Draw a layered valley at dusk. Each successive ridge is lower and darker.
    trees = {}
    for x in range(0, 640, 3):
        base = round(223 + 10*sin(x*.02) - abs(320-x)*.24)
        height = rng.randrange(10, 48)
        for y in range(base-height, base+18):
            r = int((height+y-base)*.16*(1+0.3*sin(y*1.1)))
            for dx in range(-r, r+1):
                trees[x+dx, y] = (16, 29, 59)

    def landscape(x, y):
        sky = mix((12, 14, 53), (84, 99, 167), y/169)
        sky = mix(sky, (250, 158, 146), (y-100)/90)
        d = hypot(x-424, y-81)
        sky = mix(sky, (246, 210, 183), .45*exp(-d/59))
        if (x, y) in stars:
            sky = mix(sky, (255, 254, 211), stars[x, y]/255)
        if d < 31:
            sky = mix((255, 247, 204), (255, 174, 148), (y-58)/55)
        for i in range(4):
            w = x + 250*i
            ridge = 122 + i*25 + 13*sin(w*.025) + 10*sin(w*.075) + 4*sin(w*.18) + 1.5*sin(w*.51)
            if y > ridge:
                sky = [(117, 104, 162), (87, 81, 146), (54, 60, 117), (31, 45, 93)][i]
        return trees.get((x, y), (16, 29, 59) if y > 223+10*sin(x*.02)-abs(320-x)*.24 else sky)

    png(folder/'dusk.png', 640, 320, landscape)
    clear = (0, 0, 0, 0)
    palette = dict(zip("dkbfwcoy", [(19, 21, 51), (41, 54, 94), (49, 142, 194), (75, 226, 218),
                                      (244, 246, 231), (161, 248, 227), (244, 94, 60), (255, 196, 79)]))
    hero = [
        "............yy..", "...........yo...", "......dddddd....", "....ddcwwwwwd...",
        "...dcwwwwwwwwd..", "...dcwwddddddd..", "..ddccdkkkfkkfd.", "..dfbcdkkkfkkfd.",
        "...dbbcdkkkkkd..", "...oddbcccccdd..", ".yyooyyyyyyod...", "ood.dbbfffbbd...",
        "...dcbdbbbdbbd..", "....ddkdddkkd...", ".....dkd..dkd...", "....dddd..dddd..",
    ]

    def courier(x, y):
        frame, col = divmod(x//4, 16)
        row = y//4
        if row >= 14 and frame%2:
            col = min(15, max(0, col+(1 if col < 8 else -1)*(1 if frame == 1 else -1)))
        if frame == 3 and row == 6 and col in (10, 13):
            return palette['k']
        return palette.get(hero[row][col], clear)

    png(folder/'courier.png', 256, 64, courier)

    def tile(x, y):
        index, u = divmod(x, 32)
        top = 5 + round(2*sin(x*.35)+1.4*cos(x*.85))
        if index == 0:
            return [(20, 25, 52), (24, 34, 65), (32, 45, 78)][rng.choices(range(3), [7, 2, 1])[0]]
        if y < 2:
            return (142, 236, 199)
        if y < top:
            return (52, 179, 164)
        if y < top+4:
            return (39, 93, 121)
        if index == 3 and y > 17+4*sin(u*.4):
            return clear
        return mix((30, 43, 79), (63, 75, 115), (u//7 + y//7*3 + index)%5*.1 + rng.random()*.15)

    png(folder/'tiles.png', 128, 32, tile)

    def star(x, y):
        x, y = abs(x-31.5), abs(y-31.5)
        if x+y < 21 and x*y < 65:
            return (255, 255, 224) if x+y < 10 else (255, 195, 59)
        return (255, 173, 47, 220*exp(-(x*x+y*y)/245))
    png(folder/'star.png', 64, 64, star)


def stone(folder):
    rng = random.Random(82)

    def height(x, y):
        x, y = x%64, y%64
        return min(1, min(x, y, 63-x, 63-y)*.4) + .015*sin(.7*x)*cos(y)

    def tile(x, y):
        n = .82 + (.08 if (x//64 + y//64)%2 else 0) + rng.random()*.06
        return mix((36, 42, 63), (202*n, 213*n, 235*n), height(x, y))

    def normal(x, y):
        return (128+65*(height(x-1,y)-height(x+1,y)), 128+65*(height(x,y+1)-height(x,y-1)), 245)

    png(folder/'basalt.png', 256, 256, tile)
    png(folder/'basalt_normal.png', 256, 256, normal)
    png(folder/'basalt_spec.png', 256, 256, lambda x,y: (170*height(x, y),)*3)
    png(folder/'mote.png', 64, 64, lambda x,y: (255, 255, 255, 255*max(0, 1-hypot(x-31.5, y-31.5)/32)**2))


def make_obj(path, vertices, faces, material=None):
    lines = ['# Original Vaelith demonstration mesh']
    if material:
        lines.extend([f'mtllib {material}.mtl', f'usemtl {material}'])
    for p in vertices:
        lines.append('v '+' '.join(f'{v:.6f}' for v in p))
    lines.append('s off')
    for f in faces:
        lines.append('f '+' '.join(str(i+1) for i in f))
    path.write_text('\n'.join(lines)+'\n')


def crystal(folder):
    vertices = [(0, .66, 0), (0, -.62, 0)]
    faces = []
    for i in range(6):
        a = i*tau/6
        vertices.extend([(.39*cos(a), .28, .39*sin(a)), (.28*cos(a), -.31, .28*sin(a))])
        j = i*2+2
        k = (i+1)%6*2+2
        faces.extend([(0, k, j), (j, k, k+1, j+1), (j+1, k+1, 1)])
    (folder/'quartz.mtl').write_text('newmtl quartz\nKd 0.88 0.94 1.0\nKs 0.8 0.8 0.9\nNs 64\n')
    make_obj(folder/'quartz.obj', vertices, faces, 'quartz')


def ring(folder):
    vertices, faces = [], []
    for i in range(96):
        a = i*tau/96
        for j in range(8):
            b = j*tau/8
            radius = 1+.023*cos(b)
            vertices.append((radius*cos(a), radius*sin(a), .023*sin(b)))
            def index(x, y):
                return (x%96)*8 + y%8
            faces.append((index(i,j),index(i+1,j),index(i+1,j+1),index(i,j+1)))
    make_obj(folder/'halo.obj',vertices,faces)


def sound(folder):
    def bake(name, duration, signal):
        with wave.open(str(folder/name), 'wb') as out:
            out.setparams((1, 2, 22050, 0, 'NONE', 'uncompressed'))
            raw = bytearray()
            for i in range(round(22050*duration)):
                raw.extend(struct.pack('<h', int(18000*signal(i/22050))))
            out.writeframes(raw)
    bake('jump.wav', .32, lambda t: sin(tau*(360*t+880*t*t))*sin(pi*t/.32)**2*.54)
    notes = [220, 277.18, 329.63, 493.88, 440, 329.63, 277.18, 246.94]
    def music(t):
        note = notes[int(t)]
        attack = sin(pi*(t%1))**2
        return (.36*sin(tau*note*t)*attack + .26*sin(tau*110*t) + .13*sin(tau*165*t))*sin(pi*t/8)**2
    bake('drift.wav', 8, music)


def meadow(folder):
    rng = random.Random(42)
    def grass(x, y):
        v = .48 + rng.uniform(-.13, .13) + .12*sin(tau*x/64)*cos(tau*y/128)
        return mix((86, 125, 97), (188, 210, 131), v)
    png(folder/'meadow.png', 256, 256, grass)


class LowPoly:
    """A loft connects horizontal cross sections into flat-shaded material groups."""
    def __init__(self):
        self.vertices = []
        self.groups = {}

    def loft(self, mat, center, rings, sides=8):
        cx, cz = center
        faces = self.groups.setdefault(mat, [])
        base = len(self.vertices)+1
        for y, rx, rz in rings:
            for i in range(sides):
                angle = (i+.5)*tau/sides
                self.vertices.append((cx+rx*cos(angle), y, cz+rz*sin(angle)))
        for j in range(len(rings)-1):
            start = base + j*sides
            for i in range(sides):
                a, b = start+i, start+(i+1)%sides
                faces.append((a,a+sides,b+sides,b))
        faces.append(tuple(range(base,base+sides)))
        top = base + (len(rings)-1)*sides
        faces.append(tuple(reversed(range(top,top+sides))))

    def box(self, mat, center, dimensions):
        x,y,z = center
        w,h,d = dimensions
        self.loft(mat,(x,z),[(y-h/2,w*.7071,d*.7071),(y+h/2,w*.7071,d*.7071)],4)

    def save(self, folder, name, materials):
        lines = [f'mtllib {name}.mtl', 's off']
        for point in self.vertices:
            lines.append('v '+' '.join(f'{v:.5f}' for v in point))
        for mat, faces in self.groups.items():
            lines.append('usemtl '+mat)
            for face in faces:
                lines.append('f '+' '.join(str(i) for i in face))
        (folder/(name+'.obj')).write_text('\n'.join(lines)+'\n')
        (folder/(name+'.mtl')).write_text(''.join(f'newmtl {key}\nKd {color}\nNs 48\n' for key,color in materials.items()))


def rover(folder):
    bot = LowPoly()
    for x in (-1,1):
        bot.box('joint',(.15*x,-.62,0),(.18,.44,.2))
        bot.box('shell',(.15*x,-.8,-.04),(.24,.2,.34))
        bot.box('joint',(.15*x,-.88,-.04),(.25,.055,.35))
        bot.loft('shell',(.366*x,0),[(-.21,.087,.1),(.1,.13,.16),(.18,.09,.13)])
        bot.loft('joint',(.374*x,-.015),[(-.36,.096,.105),(-.19,.1,.11)])
        bot.loft('amber',(.366*x,0),[(-.19,.109,.13),(-.125,.11,.14)])
    bot.loft('shell',(0,0),[(-.45,.24,.18),(-.32,.30,.23),(.09,.34,.24),(.2,.22,.21)])
    bot.loft('amber',(0,0),[(.12,.33,.31),(.26,.33,.31)])
    bot.loft('shell',(0,0),[(.25,.285,.25),(.35,.38,.35),(.68,.38,.35),(.78,.28,.26),(.81,.17,.16)],12)
    bot.box('joint',(0,.52,-.30),(.55,.28,.12))
    bot.box('glass',(0,.52,-.37),(.4,.065,.03))
    bot.box('joint',(0,-.045,.25),(.47,.49,.21))
    bot.box('violet',(0,-.045,.36),(.38,.39,.04))
    for i in range(3):
        bot.box('glass',(0,-.14+i*.085,.395),(.21,.036,.034))
    bot.box('joint',(-.22,.825,.015),(.025,.25,.025))
    bot.box('amber',(-.22,.96,.015),(.086,.086,.086))
    for x in (-1,1):
        bot.box('violet',(x*.367,.50,0),(.08,.235,.19))
        bot.box('glass',(x*.411,.50,0),(.025,.111,.065))
    bot.save(folder,'rover',dict(joint='.023 .037 .085',shell='.79 .84 .95',glass='.1 .9 .95',
                                 violet='.24 .094 .62',amber='1 .31 .023'))


def cedar(folder):
    tree = LowPoly()
    tree.loft('bark',(0,0),[(-.45,.17,.17),(1.6,.107,.107)],7)
    for i, mat in enumerate(['pine','needle','tips']):
        r = 1.05 - i*.187
        y = .64 + i*.79
        tree.loft(mat,(0,0),[(y,r*.9,r*.9),(y+.12,r,r),(y+1.86,.015,.015)],8)
    tree.save(folder,'cedar',dict(bark='.22 .09 .047',pine='.027 .143 .142',needle='.032 .24 .172',tips='.092 .335 .215'))


def elevation(x, z):
    # Same deterministic 32-bit lattice as HeightField.cpp, for placing static props.
    def point(a, b, seed):
        v = (a*0x9e3779b9 ^ b*0x85ebca6b ^ seed) & 0xffffffff
        v = ((v ^ (v>>16))*0x7feb352d) & 0xffffffff
        v = ((v ^ (v>>15))*0x846ca68b) & 0xffffffff
        return ((v ^ (v>>16))>>8)*(2/16777215)-1
    def blend(a, b, t):
        return a+(b-a)*t*t*(3-2*t)
    total = 0
    for i in range(4):
        f = .041*(2**i)
        a,b = math.floor(x*f),math.floor(z*f)
        seed = 318 + 7919*i
        row = lambda j: blend(point(a,j,seed),point(a+1,j,seed),x*f-a)
        total += blend(row(b),row(b+1),z*f-b)*.57/(2**i)
    return total*4.1-2.5
