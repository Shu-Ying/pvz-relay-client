import json, math, sys
import xml.etree.ElementTree as ET
from pathlib import Path

if len(sys.argv) != 3 or "--help" in sys.argv:
    print("Usage: python3 build_skeleton.py RIG_JSON OUTPUT_DIR")
    sys.exit(0 if "--help" in sys.argv else 2)
rig=json.loads(Path(sys.argv[1]).read_text())
out=Path(sys.argv[2])
out.mkdir(parents=True,exist_ok=True)

def parent(name):
    if name in ("head","arm_near_upper","arm_far_upper","leg_near_upper","leg_far_upper"):
        return "torso"
    if name=="hat": return "head"
    if name=="controller": return "hand_near"
    if name=="book": return "hand_far"
    if name=="cape": return "torso"
    for side in ("near","far"):
        for limb in ("arm","leg"):
            if name==f"{limb}_{side}_lower":
                return f"{limb}_{side}_upper"
        if name==f"hand_{side}": return f"arm_{side}_lower"
        if name==f"foot_{side}": return f"leg_{side}_lower"
    return None

def rotate(x,y,a):
    a=math.radians(a)
    return x*math.cos(a)-y*math.sin(a),x*math.sin(a)+y*math.cos(a)

for asset in rig["assets"]:
    parts={p["name"]:p for p in asset["parts"]}
    clips=asset["clips"]
    root=ET.Element("root")
    ET.SubElement(root,"fps").text=str(rig["fps"])
    def track(name):
        t=ET.SubElement(root,"track")
        ET.SubElement(t,"name").text=name
        return t
    def frame(t,values):
        f=ET.SubElement(t,"t")
        for k,v in values.items():
            ET.SubElement(f,k).text=str(round(v,5) if isinstance(v,float) else v)
    for clip in clips:
        t=track(clip["name"])
        for c in clips:
            for i in range(c["frames"]):
                frame(t,{"f":0 if c==clip else -1})
    tracks={n:track(n) for n in parts}
    anchors={a["name"]:track(a["name"]) for a in asset["anchors"]}
    for clip in clips:
        for i in range(clip["frames"]):
            u=i/max(1,clip["frames"]-1)
            wave=math.sin(2*math.pi*u)
            arc=math.sin(math.pi*u)
            name=clip["name"]
            angles={"head":3*wave,"torso":2*wave,"cape":4*wave}
            if name=="anim_walk":
                for side,sign in (("near",1),("far",-1)):
                    angles[f"leg_{side}_upper"]=22*wave*sign
                    angles[f"leg_{side}_lower"]=max(0,-18*wave*sign)
                    angles[f"arm_{side}_upper"]=-15*wave*sign
            elif name in ("anim_summon","anim_pull"):
                angles.update(arm_near_upper=35*arc,arm_near_lower=55*arc,head=-8*arc)
            elif name=="anim_eat":
                angles.update(head=12*wave,arm_near_upper=30+8*wave,arm_far_upper=-20)
            elif name=="anim_exposed":
                angles.update(torso=8*wave,head=-12*wave,arm_near_upper=-25)
            elif name in ("anim_enter","anim_exit","anim_return"):
                angles.update(leg_near_upper=12*arc,leg_far_upper=-12*arc,head=6*arc,cape=12*arc)
            elif name=="anim_death":
                angles.update(torso=-65*u,head=-25*u,arm_near_upper=45*u)
            cache={}
            def solve(n):
                if n in cache:return cache[n]
                p=parts[n]
                x,y=p["rest_x"],p["rest_y"]
                par=parent(n)
                a=angles.get(n,0)
                if par in parts:
                    px,py,pa=solve(par)
                    dx,dy=rotate(x-parts[par]["rest_x"],y-parts[par]["rest_y"],pa)
                    x,y,a=px+dx,py+dy,pa+a
                else:
                    y+=2*wave
                cache[n]=(x,y,a)
                return cache[n]
            for n,p in parts.items():
                x,y,a=solve(n)
                pivot_x=float(p.get("pivot_x",0))
                pivot_y=float(p.get("pivot_y",0))
                dx,dy=rotate(pivot_x,pivot_y,a)
                image=p["image"].removesuffix(".png")
                frame(tracks[n],dict(x=x-dx,y=y-dy,kx=a,ky=a,sx=1,sy=1,a=1-u if name=="anim_death" else 1,f=0,i=image))
            for anchor in asset["anchors"]:
                par=anchor["parent"]
                x,y,a=solve(par)
                dx,dy=rotate(anchor["x"]-parts[par]["rest_x"],anchor["y"]-parts[par]["rest_y"],a)
                frame(anchors[anchor["name"]],dict(x=x+dx,y=y+dy,kx=a,ky=a,sx=1,sy=1,a=1,f=0))
    total=sum(c["frames"] for c in clips)
    assert all(len(t.findall("t"))==total for t in root.findall("track"))
    ET.indent(root)
    dest=out/Path(asset["file"]).name
    dest.write_text("\n".join(line.rstrip() for line in "\n".join(ET.tostring(e,encoding="unicode") for e in root).splitlines()).rstrip()+"\n")
    print(f"{dest.name}: {len(parts)}部件 / {len(clips)}动作 / {total}帧")
