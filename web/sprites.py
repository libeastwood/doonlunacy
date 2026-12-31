from pathlib import Path
from PIL import Image
import sys
src,out=map(Path,sys.argv[1:3])
with out.open("w") as f:
    f.write("#pragma once\n")
    for kind in ("trike","harvester","refinery","windtrap"):
        image=Image.open(src/(kind+".png")).convert("RGBA")
        assert image.size == (512 if kind in ("trike","harvester") else 64,64)
        f.write("inline constexpr unsigned char sprite_"+kind+"[]={\n")
        data=image.tobytes()
        for i in range(0,len(data),64):
            f.write(",".join(str(x) for x in data[i:i+64])+",\n")
        f.write("};\n")
