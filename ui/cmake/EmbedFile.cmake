# Usage: cmake -DINPUT=<file> -DOUTPUT=<file.inc> -P EmbedFile.cmake
# Writes the bytes of INPUT as a comma-separated list of hex literals.
file(READ "${INPUT}" hex HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," hex "${hex}")
string(REGEX REPLACE "(0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,)" "\\1\n" hex "${hex}")
file(WRITE "${OUTPUT}" "${hex}\n")
