"""Retrieve FlippABird's posted diff and apply only the 4.7.2 task-label adjustment."""
import hashlib, json, subprocess, sys
from pathlib import Path
url='https://api.github.com/repos/godotengine/godot/issues/comments/7039091925'
if len(sys.argv)>1:
    raw=Path(sys.argv[1]).read_bytes()
else:
    raw=subprocess.check_output(['curl','-fsSL',url])
if raw.lstrip().startswith(b'diff --git'):
    patch=raw.decode('utf-8').replace('\r\n','\n')
else:
    record=json.loads(raw)
    assert record['user']['login']=='FlippABird'
    fence=chr(96)*3
    patch=record['body'].split(fence+'diff\n')[1].split('\n'+fence)[0]
adjusted=(patch.replace('PhysicsServer3DManager::JOLT_PHYSICS_NAME','"Jolt Physics"').rstrip()+'\n').encode()
if hashlib.sha256(adjusted).hexdigest() != 'c08c31f115cc83dae22228c6033764855629063424f0ed3e2338de65d7c2550b':
    raise SystemExit('Comment changed. Inspect the upstream diff before use.')
Path('adapt.patch').write_bytes(adjusted)
print('Verified adaptation saved as adapt.patch')
