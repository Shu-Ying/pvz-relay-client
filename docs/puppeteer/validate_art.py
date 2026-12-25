import json, math, sys
from pathlib import Path
from PIL import Image

if len(sys.argv) != 5 or "--help" in sys.argv:
    print("Usage: python3 validate_art.py rig-template.json RESOURCE_DIR PIVOTS_JSON OUTPUT_JSON")
    sys.exit(0 if "--help" in sys.argv else 2)
rig = json.loads(Path(sys.argv[1]).read_text())
root = Path(sys.argv[2])
pivots = json.loads(Path(sys.argv[3]).read_text())
errors = []
count = 0
for asset in rig["assets"]:
    for part in asset["parts"]:
        name = part["image"]
        try:
            with Image.open(root / name) as im:
                im.load()
                assert im.format == "PNG", "必须为PNG"
                assert 0 < im.width <= 4096 and 0 < im.height <= 4096 and im.width % 2 == 0 and im.height % 2 == 0, "2x贴图宽高须为偶数且不超过4096"
                assert "A" in im.getbands(), "缺少透明通道"
                alpha = im.getchannel("A")
                lo, hi = alpha.getextrema()
                assert lo == 0 and hi > 0, "透明背景或有效图像缺失"
                x, y = map(float, pivots[name])
                assert math.isfinite(x) and math.isfinite(y), "支点无效"
                assert 0 <= x < im.width and 0 <= y < im.height, "支点越界"
                part.update(pivot_x=x/2, pivot_y=y/2)
                count += 1
        except Exception as e:
            errors.append(f"{name}: {e}")
if errors:
    print("\n".join(errors))
    raise SystemExit(1)
Path(sys.argv[4]).write_text(json.dumps(rig, ensure_ascii=False, indent=2))
print(f"PASS: {count}张贴图及支点校验通过")
