"""Procedural art for AirXonix HD: every image is computed here, nothing is taken from the original game.
Usage: python make_art.py <output folder>        (needs numpy, scipy, opencv-python, pillow)"""
import sys, os
import numpy as np, cv2
from scipy.spatial import cKDTree
from PIL import Image, ImageDraw, ImageFont, ImageFilter

OUT = sys.argv[1]; os.makedirs(OUT, exist_ok=True)
N = 1024
yy, xx = np.mgrid[0:N, 0:N] / N

# ---------------------------------------------------------------- periodic noise
def spec(seed, beta, lo=1, hi=400, ax=1, ay=1):
    """tileable noise with a 1/f^beta spectrum, normalised to 0..1"""
    r = np.random.default_rng(seed); f = np.fft.fft2(r.standard_normal((N, N)))
    kx = np.fft.fftfreq(N)*N*ax; ky = (np.fft.fftfreq(N)*N*ay)[:, None]; k = np.sqrt(kx*kx+ky*ky); k[0, 0] = 1
    f *= np.where((k >= lo) & (k <= hi), k**(-beta), 0); v = np.real(np.fft.ifft2(f)); v = (v-v.mean())/(v.std()+1e-9)
    return np.clip(v*.18+.5, 0, 1)
def ridge(v): return 1-np.abs(v*2-1)
def warp(img, dx, dy):
    mx = ((xx+dx)*N % N).astype(np.float32); my = ((yy+dy)*N % N).astype(np.float32); a = np.pad(img, ((0, 1), (0, 1))+((0, 0),)*(img.ndim-2), mode='wrap').astype(np.float32)
    return cv2.remap(a, mx, my, cv2.INTER_LINEAR)
def vor(seed, n, jitter=1.0):
    r = np.random.default_rng(seed); p = r.random((n, 2)); ids = np.tile(np.arange(n), 9); q = np.concatenate([p+[i, j] for i in (-1, 0, 1) for j in (-1, 0, 1)])
    d, k = cKDTree(q).query(np.stack([xx.ravel(), yy.ravel()], 1), k=2); s = 1/np.sqrt(n)
    return (d[:, 0].reshape(N, N)/s, ((d[:, 1]-d[:, 0]).reshape(N, N))/s, ids[k[:, 0]].reshape(N, N))
def ss(a, b, v): t = np.clip((v-a)/(b-a), 0, 1); return t*t*(3-2*t)
def mix(a, b, t): t = t[..., None] if np.ndim(t) == 2 else t; return np.asarray(a, float)*(1-t)+np.asarray(b, float)*t
def grad(v, stops):
    xs = [s[0] for s in stops]; return np.stack([np.interp(v, xs, [s[1][c] for s in stops]) for c in range(3)], -1)
def rnd(seed, ids): return np.random.default_rng(seed).random(ids.max()+1)[ids]
def emboss(h, s): return np.clip((np.roll(h, 2, 0)-np.roll(h, -2, 0)+np.roll(h, 2, 1)-np.roll(h, -2, 1))*-s, -1, 1)[..., None]
def save(name, rgb, h):
    Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8)).save(f'{OUT}/{name}.png', optimize=False)
    h = cv2.GaussianBlur(np.pad(h, 8, mode='wrap').astype(np.float32), (0, 0), 1.1)[8:-8, 8:-8]; h = (h-h.min())/(np.ptp(h)+1e-9)
    Image.fromarray((h*255).astype(np.uint8)).convert('RGB').save(f'{OUT}/{name}_h.png'); print(name, end=' ', flush=True)

def marble(name, base, vein, dark, seed, veins=5, k=.12):
    w1, w2 = spec(seed, 1.7, 1, 40), spec(seed+1, 1.7, 1, 40); v = np.zeros((N, N))
    for i in range(3): v = np.maximum(v, ss(.90, 1, warp(ridge(spec(seed+5+i, 1.9, 1, veins*4)), (w1-.5)*k, (w2-.5)*k))*(1-.28*i))
    cl = spec(seed+9, 1.6, 1, 200); fine = spec(seed+10, .7, 20, 400)
    c = mix(dark, base, ss(.25, .7, cl)); c = mix(c, vein, np.clip(v*.8, 0, 1)); c = c*(.95+.1*fine[..., None]); save(name, c, cl*.15-v*.12)
def water(name, deep, mid, light, seed):
    a = warp(ridge(spec(seed, 1.5, 2, 60, 1, 1.6)), (spec(seed+1, 1.8, 1, 12)-.5)*.2, (spec(seed+2, 1.8, 1, 12)-.5)*.2); b = ridge(spec(seed+3, 1.2, 8, 200, 1, 1.5)); h = a*.7+b*.3
    save(name, grad(h, [(.2, deep), (.62, mid), (.93, light)]), h)
def clouds(name, sky, lo, hi, seed, cover=.5):
    w = (spec(seed+1, 1.7, 1, 20)-.5)*.10; d = warp(spec(seed, 1.45, 1, 300), w, np.roll(w, 300, 0)); s = ss(cover-.12, cover+.28, d); lit = np.clip(.5+(np.roll(d, 10, 0)-d)*3.2+(d-.5)*.6, 0, 1)
    save(name, mix(sky, mix(lo, hi, lit), s), d*.2)

def materials():
    marble('0205', (226, 234, 236), (84, 142, 148), (176, 202, 206), 11)
    marble('tst2', (188, 190, 158), (112, 100, 74), (150, 160, 122), 21)
    marble('tst8', (226, 204, 222), (166, 116, 156), (196, 164, 192), 31)
    # silk marble
    w = warp(spec(41, 2, 1, 10), (spec(42, 2, 1, 6)-.5)*.5, (spec(43, 2, 1, 6)-.5)*.5); s = .5+.5*np.sin(w*44); save('0214', grad(s, [(0, (120, 58, 78)), (.5, (204, 132, 150)), (1, (246, 206, 214))])*(.96+.08*spec(44, .6, 20)[..., None]), s*.4)
    # granite
    d0, d1, i1 = vor(51, 9000); _, _, i2 = vor(52, 2600); g = rnd(1, i1)*.6+rnd(2, i2)*.4; c = grad(g, [(0, (70, 66, 64)), (.4, (150, 142, 132)), (.75, (196, 188, 176)), (1, (232, 226, 216))]); save('tst3', c*(.86+.28*spec(53, 1.5, 1, 60)[..., None]), g*.25)
    # stone tiles
    t = 4; fx, fy = xx*t % 1, yy*t % 1; e = np.minimum(np.minimum(fx, 1-fx), np.minimum(fy, 1-fy)); bev = ss(.015, .05, e); ids = (np.floor(yy*t)*t+np.floor(xx*t)).astype(int); r = rnd(5, ids)
    n1 = spec(61, 1.5, 1, 300); off = (ids*97) % N; tx = n1[(np.arange(N)[:, None]+off) % N, (np.arange(N)[None]+off*3) % N]
    v = ss(.9, 1, ridge(tx)); c = mix(mix((146, 134, 128), (214, 188, 160), r > .5), (236, 222, 204), v*.5)*(.72+.5*tx[..., None]); c = mix((58, 52, 50), c, bev); save('tst1', c, bev*1.0+tx*.12)
    # parquet
    n = 4; cx, cy = np.floor(xx*n), np.floor(yy*n); vert = ((cx+cy) % 2).astype(bool); u = np.where(vert, yy, xx)*n % 1; w = np.where(vert, xx, yy)*n % 1; pl = np.floor(w*4); pw = w*4 % 1
    ids = (cy*n+cx)*4+pl; ids = ids.astype(int); r = rnd(7, ids); grain = spec(71, 1.0, 2, 400, 1, 14); grain2 = np.where(vert, spec(72, 1.0, 2, 400, 14, 1), grain); rings = .5+.5*np.sin((grain2*9+r*20)*3)
    e = np.minimum(np.minimum(pw, 1-pw)/4, np.minimum(u, 1-u)); bev = ss(.002, .014, e); c = mix(mix((150, 92, 44), (222, 160, 92), r), (120, 66, 28), rings*.28+.25*(1-grain2)); save('tst4', mix((44, 24, 10), c, bev), bev*.8+grain2*.12)
    # metals
    d, e, i = vor(81, 520); h = np.sqrt(np.clip(d, 0, 1))*.9+spec(82, 1, 10)*.15; c = grad(h, [(0, (255, 214, 106)), (.5, (214, 152, 40)), (1, (128, 78, 10))]); save('0117', c, h)
    b = spec(91, .9, 3, 400, 1, 26); c = grad(b, [(.2, (176, 104, 14)), (.5, (232, 158, 40)), (.85, (255, 208, 104))]); save('0057', c*(.92+.16*spec(92, 1.8, 1, 8)[..., None]), b*.35)
    d, e, i = vor(101, 150); w = spec(102, 1.5, 1, 100); c = grad(np.clip(rnd(3, i)*.5+w*.5, 0, 1), [(.1, (140, 92, 14)), (.5, (206, 152, 44)), (.9, (250, 212, 110))]); cr = ss(0, .06, e); save('0106', mix((96, 58, 6), c, cr), cr*.5+w*.5)
    # carved relief
    m = ridge(warp(spec(111, 2.2, 3, 14), (spec(112, 2, 2, 8)-.5)*.1, (spec(113, 2, 2, 8)-.5)*.1)); h = ss(.55, .8, m)-ss(.86, .97, m)*.6; c = mix((176, 92, 62), (242, 182, 146), h); save('0031', c*(.9+.2*spec(114, .8, 10)[..., None])+emboss(h, 46), h)
    # sandstone
    s = spec(121, 1.5, 1, 300, .6, 3); c = grad(s, [(.2, (170, 78, 44)), (.5, (222, 122, 76)), (.85, (246, 168, 116))]); save('0007', c*(.93+.14*spec(122, .4, 40)[..., None]), s*.6+spec(122, .4, 40)*.12)
    # moorish tile
    u, v = (xx*4 % 1)-.5, (yy*4 % 1)-.5; r = np.hypot(u, v); a = np.arctan2(v, u); star = r*(1+.22*np.cos(8*a)); c4 = np.hypot(np.abs(u)-.5, np.abs(v)-.5)
    c = np.zeros((N, N, 3))+(12, 112, 116); h = np.full((N, N), .5)
    for lim, col, hh in ((.46, (20, 148, 148), .6), (.36, (226, 232, 214), .9), (.32, (10, 86, 104), .5), (.24, (212, 164, 66), .9), (.19, (24, 168, 164), .65), (.09, (238, 240, 226), .95)): k = 1-ss(lim-.008, lim+.008, star); c = mix(c, col, k); h = h*(1-k)+hh*k
    for lim, col, hh in ((.20, (212, 164, 66), .9), (.165, (10, 86, 104), .5), (.10, (226, 232, 214), .9)): k = 1-ss(lim-.008, lim+.008, c4); c = mix(c, col, k); h = h*(1-k)+hh*k
    g = np.minimum(np.abs(u), .5-np.abs(u)); g = np.minimum(.5-np.abs(u), .5-np.abs(v)); k = ss(.004, .014, g); c = mix((30, 44, 48), c, k); h *= k; save('0040', c*(.86+.28*spec(131, 1.5, 1, 200)[..., None]), h)
    # leather
    d, e, i = vor(141, 2400); e = ss(0, .28, e); c = mix((64, 26, 14), mix((138, 66, 36), (182, 98, 58), rnd(4, i)), e); save('0049', c*(.85+.3*spec(142, 1.6, 1, 30)[..., None]), e+spec(143, .6, 20)*.1)
    # ice crystals
    w1, w2 = (spec(151, 1.8, 1, 30)-.5)*.07, (spec(152, 1.8, 1, 30)-.5)*.07; d, e, i = vor(153, 60); e = warp(e, w1, w2); d2, e2, _ = vor(154, 260); e2 = warp(e2, w1*.6, w2*.6); l = np.clip((1-ss(0, .10, e))+(1-ss(0, .08, e2))*.45, 0, 1); b = spec(155, 1.6, 1, 120); save('0052', mix(grad(b, [(.2, (16, 84, 100)), (.5, (44, 142, 156)), (.85, (120, 204, 210))]), (228, 252, 252), l*.85), l*.5+b*.3)
    # lightning marble, lava
    l = warp(ridge(spec(161, 1.9, 2, 30)), (spec(162, 1.8, 1, 14)-.5)*.2, (spec(163, 1.8, 1, 14)-.5)*.2); save('0034', grad(l, [(.3, (10, 22, 96)), (.68, (34, 66, 186)), (.86, (128, 172, 246)), (.97, (246, 250, 255))]), l*.6)
    d, e, i = vor(171, 130); w1, w2 = (spec(172, 1.7, 1, 40)-.5)*.10, (spec(173, 1.7, 1, 40)-.5)*.10; e = warp(e, w1, w2); r = spec(174, 1.2, 2, 300); g = np.clip(1-ss(0, .24, e)+(1-ss(.2, .5, r))*.4, 0, 1); save('0217', mix(grad(r, [(.2, (92, 26, 10)), (.8, (190, 74, 20))]), grad(g, [(0, (220, 70, 10)), (.6, (255, 150, 20)), (1, (255, 240, 150))]), ss(.15, .8, g)), 1-g*.8+r*.3)
    # grass
    im = Image.new('RGB', (N, N), (22, 58, 10)); hm = Image.new('L', (N, N), 0); dr, dh = ImageDraw.Draw(im), ImageDraw.Draw(hm); r = np.random.default_rng(181); tone = spec(182, 1.8, 1, 8)
    M = 26000
    for k in range(M):
        x, y = r.random(2)*N; a = -np.pi/2+r.normal()*.75; L = r.uniform(14, 34); t = k/M; b = .35+.65*t; g = tone[int(y), int(x)]; col = (int((34+96*g*r.random())*b), int((104+92*g)*b), int((14+26*r.random())*b))
        for ox in ((0, -N, N) if x < 40 or x > N-40 else (0,)):
            for oy in ((0, -N, N) if y < 40 or y > N-40 else (0,)):
                q = (x+ox, y+oy, x+ox+np.cos(a)*L, y+oy+np.sin(a)*L); dr.line(q, fill=col, width=3); dh.line(q, fill=int(60+190*t), width=3)
    save('0212', np.asarray(im.filter(ImageFilter.GaussianBlur(.6)), float), np.asarray(hm, float)/255)
    # the surroundings
    water('vol2', (6, 34, 70), (22, 82, 134), (110, 176, 214), 201); water('vol0', (0, 16, 18), (4, 82, 84), (70, 208, 198), 211); water('vol9', (2, 12, 20), (10, 92, 96), (90, 220, 206), 221)
    d = .5+.5*np.sin((yy*9+(spec(231, 2, 1, 8)-.5)*3.2)*2*np.pi); f = spec(232, .5, 30); save('vol3', grad(d, [(0, (98, 60, 28)), (.55, (164, 108, 58)), (1, (222, 168, 104))])*(.93+.14*f[..., None]), d*.9+f*.06)
    h = np.zeros((N, N)); amp = .55
    for k, (n, s) in enumerate(((24, 241), (90, 242), (360, 243))): d, e, i = vor(s, n); h += amp*(ss(0, .5, warp(e, w1, w2))*.6+rnd(s, warp(i.astype(np.float32), w1*0, w2*0).astype(int))*.4); amp *= .5
    h = h*.8+spec(244, 1.3, 2, 400)*.35; h = (h-h.min())/np.ptp(h); save('vol4', grad(h, [(0, (40, 42, 48)), (.45, (112, 114, 120)), (1, (214, 212, 208))]), h)
    clouds('sk01', (108, 158, 214), (150, 168, 190), (255, 255, 255), 251, .42); clouds('sk02', (30, 70, 124), (54, 78, 108), (176, 196, 216), 261, .52); clouds('sky3', (50, 92, 198), (92, 124, 206), (206, 222, 255), 271, .62); clouds('sky7', (84, 112, 160), (128, 100, 118), (255, 206, 164), 281, .44)

# ---------------------------------------------------------------- text art (16x the original sprite sizes)
def font(n, s): return ImageFont.truetype(f'C:/Windows/Fonts/{n}.ttf', s)
def heb(s): return any('\u0590' <= c < '\u0600' for c in s)
def vis(s):   # logical to visual order for short labels
    if not heb(s): return s
    out, run = [], ''
    for c in s[::-1]:
        if c.isdigit(): run = c+run
        else: out += [run, c]; run = ''
    return ''.join(out)+run
def label(W, H, text, style, size=.70):
    """glossy enamel plate with raised gold lettering"""
    W, H = W*16, H*16; c0, c1, t0, t1 = style; y, x = np.mgrid[0:H, 0:W]; g = mix(c0, c1, np.repeat((y/H)[..., None], 3, 2)); g = g*(1+.25*np.exp(-((y/H-.18)/.16)**2))[..., None]
    n = cv2.resize(spec(int(sum(c0)), 1.5, 1, 200).astype(np.float32), (W, H)); g = g*(.86+.28*n[..., None]); e = np.minimum(np.minimum(x, W-1-x), np.minimum(y, H-1-y)); g = mix(g, np.asarray(c1)*.45, np.clip(1-e/18, 0, 1)*.85); g = mix(g, (255, 232, 170), np.exp(-((e-26)/5.)**2)*.75)
    im = Image.fromarray(np.clip(g, 0, 255).astype(np.uint8)); s = vis(text); fn = 'segoeuib' if heb(text) else 'seguibl'; fs = int(H*size); f = font(fn, fs)
    while f.getbbox(s)[2] > W*.88: fs -= 4; f = font(fn, fs)
    m = Image.new('L', (W, H), 0); ImageDraw.Draw(m).text((W/2, H*.49), s, font=f, fill=255, anchor='mm'); bb = m.getbbox(); m = Image.fromarray(np.roll(np.asarray(m), (H-(bb[1]+bb[3]))//2, 0)); a = np.asarray(m, float)/255; k = H/24/16
    if heb(text): a = cv2.GaussianBlur(cv2.dilate(a, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (int(9*k) | 1,)*2)), (0, 0), 1)
    sh = cv2.GaussianBlur(np.roll(a, (int(16*k), int(10*k)), (0, 1)), (0, 0), 9*k); g = np.asarray(im, float)*(1-.78*sh[..., None]); ol = cv2.dilate(a, np.ones((int(11*k) | 1,)*2)); ol = cv2.GaussianBlur(ol, (0, 0), 1.2); g = mix(g, (34, 14, 8), ol)
    d = cv2.GaussianBlur(a, (0, 0), 7*k); L = np.clip((d-np.roll(d, (int(8*k), int(6*k)), (0, 1)))*2.0, -1, 1); rows = np.clip((y-bb[1])/(bb[3]-bb[1]+1), 0, 1); col = mix(t0, t1, np.repeat(rows[..., None], 3, 2))*(1+.45*L[..., None]); return Image.fromarray(np.clip(mix(g, col, a), 0, 255).astype(np.uint8))
RED, BLUE, TEAL, STONE, GREEN, ORNG, PURP = [(c, d, (255, 246, 160), (255, 170, 20)) for c, d in (((150, 40, 60), (70, 10, 30)), ((56, 84, 170), (18, 28, 84)), ((20, 120, 140), (6, 44, 66)), ((96, 106, 124), (40, 46, 60)), ((30, 140, 60), (8, 64, 28)), ((214, 90, 20), (110, 24, 6)), ((130, 50, 160), (52, 14, 80)))]
WHITE = lambda s: (s[0], s[1], (255, 255, 255), (196, 214, 240))
LABELS = {  # name: width, height, english, hebrew, style
    'm101': (128, 24, 'New Game', 'משחק חדש', RED), 'm102': (128, 24, 'Options', 'אפשרויות', RED), 'm103': (128, 24, 'High Scores', 'שיאים', RED), 'm104': (128, 24, 'Information', 'מידע', RED), 'm106': (128, 24, 'Exit', 'יציאה', RED),
    'm201': (128, 24, 'Sound', 'עוצמת צלילים', BLUE), 'm202': (128, 24, 'Music', 'עוצמת מוזיקה', BLUE), 'm203': (128, 24, 'Return', 'חזרה', BLUE), 'm204': (128, 24, 'Game Speed', 'מהירות משחק', BLUE), 'm205': (128, 24, 'Set Controls', 'הגדרת מקשים', BLUE), 'm206': (128, 24, 'Speech', 'דיבור', BLUE),
    'gm01': (128, 24, 'Quit Game', 'יציאה מהמשחק', WHITE(STONE)), 'gm02': (128, 24, 'Save Game', 'שמירת משחק', WHITE(STONE)), 'gm03': (128, 24, 'Return', 'חזרה', WHITE(STONE)), 'gm04': (128, 24, 'Load Game', 'טעינת משחק', WHITE(STONE)),
    'gove': (128, 24, 'Game Over', 'המשחק נגמר', ORNG), 'tout': (128, 24, 'Time Is Out', 'נגמר הזמן', ORNG), 'comp': (128, 24, 'Complete', 'הושלם', PURP), 'game': (64, 24, 'GAME', 'המשחק', PURP), 'paus': (64, 24, 'Pause', 'הפסקה', BLUE),
    'infs': (64, 24, 'SLOW!', 'האטה!', WHITE(PURP)), 'inft': (64, 24, '+TIME', '+זמן', WHITE(BLUE)), 'infl': (64, 24, '+LIFE', '+חיים', RED), 'infd': (64, 24, '+1000', '+1000', GREEN), 'infa': (64, 24, 'SPEED', 'האצה', WHITE(GREEN)),
    'onpp': (40, 24, 'ON', 'פועל', WHITE(GREEN)), 'offp': (40, 24, 'OFF', 'כבוי', WHITE(RED)), 'xon1': (256, 32, 'A I R   X O N I X   H D', 'A I R   X O N I X   H D', WHITE(STONE))}
def disc(im, box, c0, c1):
    x0, y0, x1, y1 = box; W, H = im.size; y, x = np.mgrid[0:H, 0:W]; cx, cy, r = (x0+x1)/2, (y0+y1)/2, (x1-x0)/2; d = np.hypot(x-cx, y-cy); a = np.clip(r-d, 0, 1); t = np.clip(np.hypot(x-cx+r*.35, y-cy+r*.45)/r/1.5, 0, 1); im.paste(Image.fromarray(mix(c0, c1, t).astype(np.uint8)), mask=Image.fromarray((a*255).astype(np.uint8)))
def coin(sym, rim, face, ink, f='seguibl'):
    im = Image.new('RGB', (512, 512)); disc(im, (4, 4, 508, 508), rim[0], rim[1]); disc(im, (42, 42, 470, 470), rim[1], rim[0]); disc(im, (56, 56, 456, 456), face[0], face[1])
    for o, c in ((8, tuple(int(v*.35) for v in face[1])), (0, ink)): ImageDraw.Draw(im).text((256+o, 250+o), sym, font=font(f, 330), fill=c, anchor='mm')
    return im
def icons():
    coin('$', ((255, 236, 150), (196, 120, 10)), ((255, 250, 190), (240, 190, 60)), (166, 60, 10)).save(f'{OUT}/mony.png'); coin('!', ((255, 120, 110), (190, 10, 20)), ((255, 255, 255), (222, 226, 236)), (30, 30, 36)).save(f'{OUT}/spee.png')
    for n, s in (('aaaa', 'A'), ('rrrr', 'R')): label(32, 32, s, RED, .8).save(f'{OUT}/{n}.png')
    y, x = np.mgrid[0:512, 0:512]; u, v = (x-256)/190., -(y-270)/190.; f = (u*u+v*v-1)**3-u*u*v*v*v; a = cv2.GaussianBlur((f < 0).astype(np.float32), (0, 0), 1.2); t = np.clip(np.hypot(u+.45, v-.5)/1.7, 0, 1); c = grad(t, [(0, (255, 214, 214)), (.16, (255, 96, 104)), (.55, (222, 16, 40)), (1, (104, 0, 22))]); Image.fromarray((c*a[..., None]).astype(np.uint8)).save(f'{OUT}/hear.png')
    im = Image.new('RGB', (512, 512)); disc(im, (4, 4, 508, 508), (250, 252, 255), (96, 108, 128)); disc(im, (44, 44, 468, 468), (40, 70, 130), (12, 24, 60)); d = ImageDraw.Draw(im)
    for k in range(12): a = k*np.pi/6; l = 150 if k % 3 == 0 else 170; d.line((256+l*np.sin(a), 256-l*np.cos(a), 256+190*np.sin(a), 256-190*np.cos(a)), fill=(255, 226, 130), width=16 if k % 3 == 0 else 9)
    d.line((256, 256, 256, 112), fill=(255, 255, 255), width=20); d.line((256, 256, 356, 310), fill=(255, 190, 60), width=24); d.ellipse((234, 234, 278, 278), fill=(255, 255, 255)); im.filter(ImageFilter.GaussianBlur(.8)).save(f'{OUT}/clck.png')
    r = np.hypot(x-255.5, y-255.5)/256; Image.fromarray(np.repeat((np.clip(1-r, 0, 1)**1.6*255)[..., None], 3, 2).astype(np.uint8)).save(f'{OUT}/vzrv.png'); Image.fromarray(np.repeat((np.clip(1-r, 0, 1)**2.2*200)[..., None], 3, 2).astype(np.uint8)).save(f'{OUT}/lvzr.png')
def texts():
    for n, (w, h, en, he, st) in LABELS.items():
        label(w, h, en, st).save(f'{OUT}/{n}.png')
        if he != en: label(w, h, he, st, .74).save(f'{OUT}/{n}_he.png')
if __name__ == '__main__':
    what = sys.argv[2:] or ['materials', 'icons', 'texts']
    for w in what: globals()[w]()
    print('done')
