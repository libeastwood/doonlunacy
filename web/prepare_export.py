from pathlib import Path
import sys, gzip
root=Path(sys.argv[1])
p=root/"godot/index.html"
s=p.read_text()
anchor='<script src="index.js"></script>'
assert s.count(anchor)==1
s=s.replace(anchor, '''<script>
window.DoonWeb=parent.DoonWeb;
window.addEventListener('keydown',e=>{
  if(!e.repeat && ['F10','F6'].includes(e.key)){
    e.preventDefault();e.stopImmediatePropagation();window.DoonWeb.key(e.key);
  }
},true);
</script>'''+anchor)
p.write_text(s)
# The existing static website has a per-file limit. The exact original
# WebAssembly bytes are streamed through gzip, as in its playtest.
wasm=root/"godot/index.wasm"
assert wasm.read_bytes()[:4]==b"\0asm"
blob=wasm.read_bytes()
packed=gzip.compress(blob,compresslevel=9,mtime=0)
assert gzip.decompress(packed)==blob and len(packed)<25*1024*1024
(root/"godot/engine.bin").write_bytes(packed)
wasm.unlink()
js=root/"godot/index.js"
s=js.read_text()
needle="return fetch(file).then(function (response) {"
assert s.count(needle)==1
s=s.replace(needle,'''const engineFile = file === 'index.wasm';
        return fetch(engineFile ? 'engine.bin' : file).then(function (response) {
            if (engineFile && response.ok) {
                const stream = response.body.pipeThrough(new DecompressionStream('gzip'));
                response = new Response(stream, { headers: { 'Content-Type': 'application/wasm' } });
            }''')
js.write_text(s)
assert (root/"sdl-field.wasm").read_bytes()[:4]==b"\0asm"
assert all(f.stat().st_size<25*1024*1024 for f in root.rglob("*") if f.is_file())
