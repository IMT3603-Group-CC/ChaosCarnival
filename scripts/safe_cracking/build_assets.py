import unreal as u
from pathlib import Path

ROOT='/Game/Minigames/SafeCracking'
tools=u.AssetToolsHelpers.get_asset_tools()
src=Path(u.Paths.project_saved_dir())/'SafeCracking'/'Sources'
for name in ('Art','Input','Audio','UI'):
    u.EditorAssetLibrary.make_directory(ROOT+'/'+name)

def make(name,folder,cls,factory):
    path=ROOT+'/'+folder+'/'+name
    return u.load_asset(path) or tools.create_asset(name,ROOT+'/'+folder,cls,factory)

if not u.EditorAssetLibrary.does_asset_exist(ROOT+'/Art/M_SafePaint'):
    mat=make('M_SafePaint','Art',u.Material,u.MaterialFactoryNew())
    color=u.MaterialEditingLibrary.create_material_expression(mat,u.MaterialExpressionVectorParameter,-350,0)
    color.set_editor_property('parameter_name','Color')
    color.set_editor_property('default_value',u.LinearColor(.78,.64,.36,1))
    u.MaterialEditingLibrary.connect_material_property(color,'',u.MaterialProperty.MP_BASE_COLOR)
    rough=u.MaterialEditingLibrary.create_material_expression(mat,u.MaterialExpressionConstant,-350,150)
    rough.set_editor_property('r',.68)
    u.MaterialEditingLibrary.connect_material_property(rough,'',u.MaterialProperty.MP_ROUGHNESS)
    u.MaterialEditingLibrary.recompile_material(mat)
    u.EditorAssetLibrary.save_loaded_asset(mat)

tasks=[]
for file in src.iterdir():
    folder='Art' if file.suffix=='.obj' else 'Audio'
    task=u.AssetImportTask()
    task.set_editor_property('filename',str(file))
    task.set_editor_property('destination_path',ROOT+'/'+folder)
    task.set_editor_property('destination_name',file.stem)
    task.set_editor_property('automated',True)
    task.set_editor_property('save',True)
    task.set_editor_property('replace_existing',True)
    if file.suffix=='.obj':
        options=u.FbxImportUI()
        options.set_editor_property('import_materials',False)
        options.set_editor_property('import_textures',False)
        options.set_editor_property('import_mesh',True)
        options.set_editor_property('import_as_skeletal',False)
        options.set_editor_property('mesh_type_to_import',u.FBXImportType.FBXIT_STATIC_MESH)
        task.set_editor_property('options',options)
    tasks.append(task)
tools.import_asset_tasks(tasks)
rotate=make('IA_SafeRotate','Input',u.InputAction,u.InputAction_Factory())
rotate.set_editor_property('value_type',u.InputActionValueType.AXIS2D)
rotate.set_editor_property('accumulation_behavior',u.InputActionAccumulationBehavior.CUMULATIVE)
confirm=make('IA_SafeConfirm','Input',u.InputAction,u.InputAction_Factory())
confirm.set_editor_property('value_type',u.InputActionValueType.BOOLEAN)
mapping=make('IMC_SafeCracking','Input',u.InputMappingContext,u.InputMappingContext_Factory())
mapping.unmap_all()
def input_key(name):
    key=u.Key()
    key.set_editor_property('key_name',name)
    return key
bindings=[]
for key in ('A','D','Left','Right'):
    binding=u.EnhancedActionKeyMapping()
    binding.set_editor_property('action',rotate)
    binding.set_editor_property('key',input_key(key))
    if key in ('D','Right'):
        swizzle=u.InputModifierSwizzleAxis(outer=mapping)
        swizzle.set_editor_property('order',u.InputAxisSwizzle.YXZ)
        binding.set_editor_property('modifiers',[swizzle])
    bindings.append(binding)
binding=u.EnhancedActionKeyMapping()
binding.set_editor_property('action',confirm)
binding.set_editor_property('key',input_key('Enter'))
bindings.append(binding)
data=u.InputMappingContextMappingData()
data.set_editor_property('mappings',bindings)
mapping.set_editor_property('default_key_mappings',data)
for asset in (rotate,confirm,mapping): u.EditorAssetLibrary.save_loaded_asset(asset,False)
u.log('SAFE_MAPPINGS '+str(mapping.get_editor_property('default_key_mappings')))
u.log('SAFE_ASSETS_CREATED')
