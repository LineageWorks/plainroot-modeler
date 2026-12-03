from pathlib import Path
import sys


source, output = map(Path, sys.argv[1:])
image = source.read_bytes()
rows = [", ".join(f"0x{byte:02x}" for byte in image[start:start + 12])
        for start in range(0, len(image), 12)]
output.write_text("#pragma once\n\ninline constexpr unsigned char modeler_brand[] = {\n"
                  + "".join(f"  {row},\n" for row in rows) + "};\n", encoding="ascii")
