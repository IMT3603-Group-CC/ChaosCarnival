import unreal as u
import json
from pathlib import Path
root='/Game/Minigames/SafeCracking'
mapping=u.load_asset(root+'/Input/IMC_SafeCracking')
data={'mappings':[]}
for m in mapping.get_editor_property('default_key_mappings').get_editor_property('mappings'):
    data['mappings'].append({'key':str(m.key.get_editor_property('key_name')),'action':m.action.get_path_name(),'type':str(m.action.get_editor_property('value_type'))})
mesh=u.load_asset(root+'/Art/SM_SafeBevel')
data['mesh_bounds']=str(mesh.get_bounds())
Path(u.Paths.project_saved_dir()+'SafeCracking/asset-inspection.json').write_text(json.dumps(data,indent=2))
u.log('SAFE_INSPECT '+str(data))
