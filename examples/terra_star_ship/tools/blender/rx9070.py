"""Select the RX 9070 for this Blender background process, before -a or -f."""
import bpy

if not bpy.app.background:
    raise RuntimeError('Use -b to keep the device selection local to this render.')

prefs = bpy.context.preferences.addons['cycles'].preferences
prefs.compute_device_type = 'HIP'
# At sprite resolution, HIP RT scene synchronization costs more than tracing saves.
prefs.use_hiprt = False
devices = prefs.get_devices_for_type('HIP')
for device in devices:
    device.use = device.type == 'HIP' and 'RX 9070' in device.name
if not any(d.use for d in devices):
    raise RuntimeError('Cycles could not find a Radeon RX 9070 via HIP.')

scene = bpy.context.scene
scene.cycles.device = 'GPU'
scene.cycles.denoising_use_gpu = True
scene.render.use_persistent_data = True
print('Cycles HIP, HIP RT off:', [d.name for d in devices if d.use], flush=True)
