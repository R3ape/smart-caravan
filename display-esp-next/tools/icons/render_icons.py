#!/usr/bin/env python3
# Rendert die Demo-SVG-Line-Icons mit Pillow zu weissen Icons auf transparent.
# Eigener Mini-SVG-Pfad-Rasterizer (M/L/H/V/C/S/Q/T/A/Z, circle, rect), Stroke.
import math, re, os
from PIL import Image, ImageDraw

SS = 10          # Supersampling
OUT = 32         # Zielgroesse
VB = 24.0        # viewBox 0..24
SW = 1.9         # stroke-width in viewBox-Einheieten
SCALE = OUT * SS / VB

def num_iter(s):
    for m in re.finditer(r'[-+]?(?:\d*\.\d+|\d+\.?)(?:[eE][-+]?\d+)?', s):
        yield float(m.group())

def tokenize(d):
    toks = re.findall(r'[MmLlHhVvCcSsQqTtAaZz]|[-+]?(?:\d*\.\d+|\d+\.?)(?:[eE][-+]?\d+)?', d)
    return toks

def flatten_cubic(p0,p1,p2,p3,n=18):
    pts=[]
    for i in range(1,n+1):
        t=i/n; mt=1-t
        x=mt*mt*mt*p0[0]+3*mt*mt*t*p1[0]+3*mt*t*t*p2[0]+t*t*t*p3[0]
        y=mt*mt*mt*p0[1]+3*mt*mt*t*p1[1]+3*mt*t*t*p2[1]+t*t*t*p3[1]
        pts.append((x,y))
    return pts

def flatten_quad(p0,p1,p2,n=14):
    pts=[]
    for i in range(1,n+1):
        t=i/n; mt=1-t
        x=mt*mt*p0[0]+2*mt*t*p1[0]+t*t*p2[0]
        y=mt*mt*p0[1]+2*mt*t*p1[1]+t*t*p2[1]
        pts.append((x,y))
    return pts

def flatten_arc(p0, rx, ry, phi, large, sweep, p1, n=24):
    # Endpoint -> center parameterization (W3C)
    x0,y0=p0; x1,y1=p1
    if rx==0 or ry==0: return [p1]
    phi=math.radians(phi); cosp=math.cos(phi); sinp=math.sin(phi)
    dx=(x0-x1)/2; dy=(y0-y1)/2
    x1p= cosp*dx+sinp*dy; y1p=-sinp*dx+cosp*dy
    rx=abs(rx); ry=abs(ry)
    lam=(x1p*x1p)/(rx*rx)+(y1p*y1p)/(ry*ry)
    if lam>1: s=math.sqrt(lam); rx*=s; ry*=s
    denom=(rx*rx*y1p*y1p+ry*ry*x1p*x1p)
    num=rx*rx*ry*ry-rx*rx*y1p*y1p-ry*ry*x1p*x1p
    co=math.sqrt(max(0,num/denom)) if denom else 0
    if large==sweep: co=-co
    cxp=co*rx*y1p/ry; cyp=-co*ry*x1p/rx
    cx=cosp*cxp-sinp*cyp+(x0+x1)/2
    cy=sinp*cxp+cosp*cyp+(y0+y1)/2
    def ang(ux,uy,vx,vy):
        d=math.sqrt((ux*ux+uy*uy)*(vx*vx+vy*vy))
        c=max(-1,min(1,(ux*vx+uy*vy)/d)) if d else 1
        a=math.acos(c)
        if ux*vy-uy*vx<0: a=-a
        return a
    th0=ang(1,0,(x1p-cxp)/rx,(y1p-cyp)/ry)
    dth=ang((x1p-cxp)/rx,(y1p-cyp)/ry,(-x1p-cxp)/rx,(-y1p-cyp)/ry)
    if not sweep and dth>0: dth-=2*math.pi
    if sweep and dth<0: dth+=2*math.pi
    pts=[]
    for i in range(1,n+1):
        th=th0+dth*i/n
        x=cosp*rx*math.cos(th)-sinp*ry*math.sin(th)+cx
        y=sinp*rx*math.cos(th)+cosp*ry*math.sin(th)+cy
        pts.append((x,y))
    return pts

def parse_path(d):
    toks=tokenize(d); i=0; cx=cy=0; sx=sy=0
    subpaths=[]; cur=None; cmd=None; prev_cubic=None; prev_quad=None
    def nf():
        nonlocal i
        v=float(toks[i]); i+=1; return v
    while i<len(toks):
        t=toks[i]
        if re.match(r'[A-Za-z]',t): cmd=t; i+=1
        rel=cmd.islower(); C=cmd.upper()
        if C=='M':
            x=nf(); y=nf()
            if rel: x+=cx; y+=cy
            cx,cy=x,y; sx,sy=x,y
            cur=[(cx,cy)]; subpaths.append([cur,False]); prev_cubic=prev_quad=None
            cmd='l' if rel else 'L'
        elif C=='L':
            x=nf(); y=nf()
            if rel: x+=cx; y+=cy
            cx,cy=x,y; cur.append((cx,cy)); prev_cubic=prev_quad=None
        elif C=='H':
            x=nf();
            if rel: x+=cx
            cx=x; cur.append((cx,cy)); prev_cubic=prev_quad=None
        elif C=='V':
            y=nf();
            if rel: y+=cy
            cy=y; cur.append((cx,cy)); prev_cubic=prev_quad=None
        elif C=='C':
            x1=nf();y1=nf();x2=nf();y2=nf();x=nf();y=nf()
            if rel: x1+=cx;y1+=cy;x2+=cx;y2+=cy;x+=cx;y+=cy
            cur+=flatten_cubic((cx,cy),(x1,y1),(x2,y2),(x,y)); prev_cubic=(x2,y2); cx,cy=x,y; prev_quad=None
        elif C=='S':
            x2=nf();y2=nf();x=nf();y=nf()
            if rel: x2+=cx;y2+=cy;x+=cx;y+=cy
            if prev_cubic: x1=2*cx-prev_cubic[0]; y1=2*cy-prev_cubic[1]
            else: x1,y1=cx,cy
            cur+=flatten_cubic((cx,cy),(x1,y1),(x2,y2),(x,y)); prev_cubic=(x2,y2); cx,cy=x,y; prev_quad=None
        elif C=='Q':
            x1=nf();y1=nf();x=nf();y=nf()
            if rel: x1+=cx;y1+=cy;x+=cx;y+=cy
            cur+=flatten_quad((cx,cy),(x1,y1),(x,y)); prev_quad=(x1,y1); cx,cy=x,y; prev_cubic=None
        elif C=='T':
            x=nf();y=nf()
            if rel: x+=cx;y+=cy
            if prev_quad: x1=2*cx-prev_quad[0]; y1=2*cy-prev_quad[1]
            else: x1,y1=cx,cy
            cur+=flatten_quad((cx,cy),(x1,y1),(x,y)); prev_quad=(x1,y1); cx,cy=x,y; prev_cubic=None
        elif C=='A':
            rx=nf();ry=nf();phi=nf();large=nf();sweep=nf();x=nf();y=nf()
            if rel: x+=cx;y+=cy
            cur+=flatten_arc((cx,cy),rx,ry,phi,int(large),int(sweep),(x,y)); cx,cy=x,y; prev_cubic=prev_quad=None
        elif C=='Z':
            subpaths[-1][1]=True; cx,cy=sx,sy; prev_cubic=prev_quad=None
        else:
            i+=1
    return subpaths

def draw_polyline(dr, pts, closed, w):
    if len(pts)<2:
        if pts:
            x,y=pts[0]; r=w/2; dr.ellipse([x-r,y-r,x+r,y+r], fill=255)
        return
    p=[(x*SCALE,y*SCALE) for x,y in pts]
    if closed: p=p+[p[0]]
    dr.line(p, fill=255, width=int(round(w)), joint='curve')
    r=w/2.0
    for x,y in p:  # runde Caps/Joins
        dr.ellipse([x-r,y-r,x+r,y+r], fill=255)

def render_icon(elements, name):
    img=Image.new('L',(OUT*SS,OUT*SS),0)
    dr=ImageDraw.Draw(img)
    w=SW*SCALE
    for el in elements:
        kind=el[0]
        if kind=='path':
            for sub,closed in parse_path(el[1]):
                draw_polyline(dr, sub, closed, w)
        elif kind=='circle':
            cx,cy,r,fill=el[1]
            cx*=SCALE; cy*=SCALE; r*=SCALE
            if fill:
                dr.ellipse([cx-r,cy-r,cx+r,cy+r], fill=255)
            else:
                dr.ellipse([cx-r,cy-r,cx+r,cy+r], outline=255, width=int(round(w)))
        elif kind=='rect':
            x,y,ww,hh,rx=el[1]
            x*=SCALE;y*=SCALE;ww*=SCALE;hh*=SCALE;rx*=SCALE
            dr.rounded_rectangle([x,y,x+ww,y+hh], radius=rx, outline=255, width=int(round(w)))
        elif kind=='gear':
            cx,cy,rout,rin,teeth=el[1]
            cx*=SCALE;cy*=SCALE;rout*=SCALE;rin*=SCALE
            import math as _m
            pts=[]
            steps=teeth*4
            for i in range(steps):
                a=2*_m.pi*i/steps
                # tooth top region vs valley
                phase=(i % 4)
                r = rout if phase in (1,2) else rin
                pts.append((cx+r*_m.cos(a), cy+r*_m.sin(a)))
            p=pts+[pts[0]]
            dr.line(p, fill=255, width=int(round(w)), joint='curve')
            hr=rin*0.5
            dr.ellipse([cx-hr,cy-hr,cx+hr,cy+hr], outline=255, width=int(round(w)))
    img=img.resize((OUT,OUT), Image.LANCZOS)
    # RGBA weiss + Alpha aus Graustufe
    rgba=Image.new('RGBA',(OUT,OUT),(255,255,255,0))
    rgba.putalpha(img)
    return rgba

# Icon-Definitionen (aus dem Demo). ('path', d) / ('circle',(cx,cy,r,fill)) / ('rect',(x,y,w,h,rx))
ICONS = {
 'water':[('path','M12 2s7 7.5 7 13a7 7 0 0 1-14 0c0-5.5 7-13 7-13Z'),('path','M7.5 16c2.7 1.6 6.3 1.6 9 0')],
 'battery':[('rect',(3,6,18,14,2)),('path','M8 6V3h8v3M8 13h4M10 11v4M15 13h3')],
 'sun':[('circle',(12,12,4,False)),('path','M12 1v3M12 20v3M1 12h3M20 12h3M4.2 4.2l2.1 2.1M17.7 17.7l2.1 2.1M19.8 4.2l-2.1 2.1M6.3 17.7l-2.1 2.1')],
 'plug':[('path','M8 3v7M16 3v7M5 10h14v2a7 7 0 0 1-14 0v-2ZM12 19v4')],
 'flame':[('path','M13 2c1 5-4 6-4 11 0 2 1.2 3 3 3-1-3 2-4 2-7 3 3 5 5 5 8a7 7 0 1 1-14 0c0-6 5-8 8-15Z')],
 'door':[('path','M5 3h13v18H5zM8 5l7 1v13l-7 1z'),('circle',(13,13,0.9,True))],
 'thermo':[('path','M9 14.8V5a3 3 0 0 1 6 0v9.8a5 5 0 1 1-6 0Z'),('path','M12 7v9')],
 'home':[('path','M3 11.5 12 4l9 7.5'),('path','M5.5 10v10h13V10M9.5 20v-6h5v6')],
 'level':[('path','M12 3 2.5 20h19L12 3Z'),('path','M8 17h8')],
 'bolt':[('path','M13 2 5 13h6l-1 9 9-12h-6V2Z')],
 'chevron':[('path','M9 4l8 8-8 8')],
 'cloud':[('path','M6 18a4 4 0 1 1 1-7.9A6 6 0 0 1 18.7 12 3 3 0 1 1 18 18Z')],
 'wifi':[('path','M3 9a14 14 0 0 1 18 0M6 12.5a9 9 0 0 1 12 0M9.5 16a4 4 0 0 1 5 0'),('circle',(12,20,0.9,True))],
 'chart':[('path','M4 19V5M4 19h16'),('path','m7 15 4-5 3 2 4-6')],
 'devices':[('rect',(3,4,12,12,2)),('path','M7 20h4M9 16v4'),('rect',(15,9,6,10,1.5))],
 'cpu':[('rect',(6,6,12,12,2)),('rect',(9,9,6,6,0)),('path','M9 2v4M15 2v4M9 18v4M15 18v4M2 9h4M18 9h4M2 15h4M18 15h4')],
 'bluetooth':[('path','m8 5 8 14V5L8 19l8-7Z')],
 'display':[('rect',(2,4,20,14,2)),('path','M8 22h8M12 18v4')],
 'refresh':[('path','M20 7V3l-3 3a8 8 0 1 0 2 8M4 17v4l3-3')],
 'settings':[('gear',(12,12,10,7,7))],
}

os.makedirs('/tmp/claude-501/icons', exist_ok=True)
sheet=Image.new('RGBA',(OUT*len(ICONS), OUT),(20,30,36,255))
for idx,(name,els) in enumerate(ICONS.items()):
    ic=render_icon(els,name)
    ic.save(f'/tmp/claude-501/icons/{name}.png')
    sheet.paste(ic,(idx*OUT,0),ic)
sheet.save('/tmp/claude-501/icons_sheet.png')
print('rendered', list(ICONS.keys()))
