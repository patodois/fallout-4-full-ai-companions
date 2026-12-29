# Faz o SWF vazio (AS3, 1280x720, 60 quadros) que a caixa de texto usa como palco. uso: python swf_vazio.py saida.swf
import struct,sys
def rect(l,a):
    n=max(l,a).bit_length()+1;b=format(n,"05b")+"".join(format(v,"0%db"%n) for v in(0,l,0,a));b+="0"*(-len(b)%8)
    return bytes(int(b[i:i+8],2) for i in range(0,len(b),8))
tag=lambda c,d=b"":struct.pack("<H",c<<6|len(d))+d
corpo=rect(1280*20,720*20)+struct.pack("<HH",60<<8,1)+tag(69,struct.pack("<I",8))+tag(9,b"\0\0\0")+tag(1)+tag(0)
open(sys.argv[1],"wb").write(b"FWS"+bytes([11])+struct.pack("<I",len(corpo)+8)+corpo)
