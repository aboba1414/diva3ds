"""Convert the local HOME banner without the Euler pole flips at 90 and 270."""
import math
from pathlib import Path
import sys

converter = Path(sys.argv.pop(1)).resolve()
sys.path.insert(0, str(converter.parent))
import main as cg

original = cg.quat_to_euler
angles = []
def yaw(x, y, z, w):
    if x or z:
        return original(x,y,z,w)
    angle = 2 * math.atan2(y,w)
    angles.append(angle)
    return cg.Vector3(0, angle, 0)

cg.quat_to_euler = yaw
cg.main()
if len(angles)<2 or not math.isclose(angles[-1]-angles[0], math.tau, abs_tol=1e-5) or any(
        b<a or b-a>=math.pi for a,b in zip(angles,angles[1:])):
    raise ValueError("Invalid HOME turntable track")
print("HOME yaw keys",len(angles), "degrees",round(math.degrees(angles[-1])))
