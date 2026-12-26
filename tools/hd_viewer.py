#!/usr/bin/env python3
"""A page to judge HD packs by: the original and each pack side by side (docs/PHASE3_PLAN.md).

    hd_viewer.py EXPORT_DIR OUT.html [--set tools/hd_testset.json] NAME=PACK_DIR...

Each group of the set gets a row: the animation plays (or steps with the arrow keys), all
versions in step, at the same size. The page holds the game's art: keep it to yourself.
"""
import argparse, base64, json, os
from hd_pack import in_group

PAGE = """<!doctype html><meta charset="utf-8"><title>HD packs</title>
<meta name="viewport" content="width=device-width">
<style>
:root{color-scheme:dark}body{margin:0;background:#1b1d1c;color:#dcdfd9;font:15px/1.5 system-ui,sans-serif}
header{position:sticky;top:0;z-index:1;background:#1b1d1c;border-bottom:1px solid #3a3e3b;padding:10px 20px;display:flex;flex-wrap:wrap;gap:8px 20px;align-items:center}
h1{font-size:17px;margin:0}h2{font-size:15px;margin:0 0 8px}section{padding:18px 20px;border-bottom:1px solid #2c302d}
.row{display:flex;flex-wrap:wrap;gap:16px}figure{margin:0}figcaption{font-size:13px;color:#a3aaa2;margin-top:4px}
.box{overflow:hidden;position:relative}img{position:absolute;image-rendering:pixelated}
input[type=range]{width:140px;vertical-align:middle}
</style><header><h1>HD packs</h1>
<label>Zoom <input id=z type=range min=1 max=6 value=3></label>
<label>Speed <input id=s type=range min=1 max=30 value=10></label>
<label><input id=p type=checkbox checked> Play</label>
<label>Ground <select id=g><option value="#8a7a4e">desert<option value="#d9d6da">snow<option value="#4f5d3a">grass<option value="#777">grey</select></label>
<span>Paused: left and right arrow keys step</span></header><main></main><script>
const D=__DATA__;const $=i=>document.getElementById(i),M=document.querySelector('main');let t=0;const V=[];
for(const g of D.groups){const s=document.createElement('section');s.innerHTML='<h2></h2><div class=row></div>';
 s.firstChild.textContent=g.name+' ('+g.frames.length+')';
 D.versions.forEach((v,k)=>{const n=g.frames.filter(x=>x.src[k]).length;if(!n)return;const f=document.createElement('figure');f.innerHTML='<div class=box><img alt=""></div><figcaption></figcaption>';
  f.lastChild.textContent=n<g.frames.length?`${v} (${n} of ${g.frames.length} frames, else the last)`:v;s.lastChild.append(f);V.push({g,k,b:f.firstChild,i:f.querySelector('img')})});M.append(s)}
function draw(){const z=+$('z').value;for(const v of V){let f=v.g.frames[t%v.g.frames.length];if(!f.src[v.k])f=v.f||v.g.frames.find(x=>x.src[v.k]);v.f=f;const q=f.src[v.k];
 const W=Math.max(...v.g.frames.map(x=>x.w)),H=Math.max(...v.g.frames.map(x=>x.h));
 v.b.style.cssText=`width:${W*z}px;height:${H*z}px;background:${$('g').value}`;
 if(v.q!==q)v.i.src=v.q=q;v.i.style.cssText=`width:${f.w*z}px;height:${f.h*z}px;left:${(W-f.w)*z/2}px;top:${(H-f.h)*z}px`}}
let last=0;function tick(n){if($('p').checked&&n-last>1000/$('s').value){t++;last=n;draw()}requestAnimationFrame(tick)}
addEventListener('keydown',e=>{const d={ArrowRight:1,ArrowLeft:-1}[e.key];if(d&&!$('p').checked&&e.target.type!='range'){t=Math.max(0,t+d);draw()}});
for(const i of ['z','g'])$(i).oninput=draw;draw();requestAnimationFrame(tick)
</script>"""


def uri(path):
    if not os.path.exists(path):
        return ""
    with open(path, "rb") as f:
        return "data:image/png;base64," + base64.b64encode(f.read()).decode()


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("export"), p.add_argument("out"), p.add_argument("packs", nargs="+", metavar="NAME=PACK_DIR")
    p.add_argument("--set", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "hd_testset.json"))
    o = p.parse_args()
    packs = [x.partition("=")[::2] for x in o.packs]
    with open(os.path.join(o.export, "manifest.json")) as f:
        assets = json.load(f)["assets"]
    with open(o.set) as f:
        groups = json.load(f)
    data = {"versions": ["original"] + [n for n, _ in packs], "groups": []}
    for name, g in groups.items():
        frames = [{"w": a["w"], "h": a["h"], "src": [uri(os.path.join(d, n + ".png")) for d in
                   [o.export] + [d for _, d in packs]]}
                  for n, a in sorted(assets.items(), key=lambda x: x[1]["id"]) if in_group(g, a)]
        if frames:
            data["groups"].append({"name": name, "frames": frames})
    with open(o.out, "w") as f:
        f.write(PAGE.replace("__DATA__", json.dumps(data)))
    print("%s: %d groups" % (o.out, len(data["groups"])))


if __name__ == "__main__":
    main()
