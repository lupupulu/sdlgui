"""生成仅供 sdlgui-theme 修复和覆盖命令使用的主题文件表。"""
from pathlib import Path
import json
import sys

output = Path(sys.argv[1])
index = Path(sys.argv[2])
index_data = index.read_bytes()
with output.open("w", encoding="utf-8") as out:
    out.write("static const unsigned char theme_index_data[]={\n")
    for pos in range(0, len(index_data), 24):
        out.write("    " + ",".join(map(str, index_data[pos:pos+24])) + ",\n")
    out.write("};\n")

rows = []
with output.open("a", encoding="utf-8") as out:
    for i, source in enumerate(map(Path, sys.argv[3:])):
        data = source.read_bytes()
        out.write(f"static const unsigned char asset_{i}[]={{\n")
        for pos in range(0, len(data), 24):
            out.write("    " + ",".join(map(str, data[pos:pos+24])) + ",\n")
        out.write("};\n")
        name = json.dumps(source.relative_to("assets/default").as_posix())
        rows.append(f"    {{.name={name},.data=asset_{i},.size=sizeof(asset_{i})}},\n")
    out.write("static const theme_asset_t assets[]={\n")
    out.writelines(rows)
    out.write("};\n")
