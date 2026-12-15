"""Prepare Daigo's high detail skin in the local assembled character folder."""
import unreal as ue

assets=ue.EditorAssetLibrary
materials=ue.MaterialEditingLibrary
base='/Game/MetaHumans/Daigo/Face/Materials/'
source=base+'MI_Face_Skin_Baked_LOD1_VT'
dest=base+'MI_Mori_Portrait_VT'
switch='Use Micro Skin Details'


def build():
    if not assets.does_asset_exist(source):
        ue.log("MORI face assembly is optional. Using the standard actor.")
        return
    original=assets.load_asset(source)
    if not isinstance(original,ue.MaterialInstanceConstant):
        raise TypeError('Expected the assembled face material')
    parent=original.get_editor_property('parent')
    if not parent or parent.get_name()!='MI_Head_Baked_LOD0_VT':
        raise ValueError('Daigo parent changed, inspect the assembled material')
    if not materials.get_material_instance_static_switch_parameter_value(parent,switch):
        raise ValueError('The current skin parent lacks micro detail')
    if assets.does_asset_exist(dest):
        face=assets.load_asset(dest)
    else:
        face=assets.duplicate_asset(source,dest)
    if not face or face.get_editor_property('parent')!=parent or face==original:
        raise ValueError('Daigo skin duplicate is incompatible')
    if not materials.set_material_instance_static_switch_parameter_value(face,switch,True):
        raise RuntimeError('Missing micro detail switch')
    for name,value in [('Micro Skin Normal Strength',.82),('Micro Skin Tiling',35.0)]:
        if not materials.set_material_instance_scalar_parameter_value(face,name,value):
            raise RuntimeError('Could not set '+name)
    materials.update_material_instance(face)
    if not materials.get_material_instance_static_switch_parameter_value(face,switch):
        raise ValueError('Switch was not saved')
    for name in materials.get_texture_parameter_names(original):
        get=materials.get_material_instance_texture_parameter_value
        if get(original,name)!=get(face,name):
            raise RuntimeError('Skin map changed '+str(name))
    if not assets.save_loaded_asset(face,False):
        raise RuntimeError('Could not save Daigo skin')
    ue.log('MORI portrait skin saved '+dest)


def game_skin(source_path, dest_path, face):
    """These optional instances keep every texture reference owned by the assembled character."""
    if not assets.does_asset_exist(source_path):
        return
    skin=assets.load_asset(source_path)
    if not isinstance(skin,ue.MaterialInstanceConstant):
        raise TypeError('Expected a MetaHuman bake')
    prototype=assets.load_asset(dest_path) if assets.does_asset_exist(dest_path) else assets.duplicate_asset(source_path,dest_path)
    if not prototype or prototype==skin or prototype.get_editor_property('parent')!=skin.get_editor_property('parent'):
        raise RuntimeError('Incompatible training material')
    flag='Use Global Adjustments Post-Bake'
    if not materials.set_material_instance_static_switch_parameter_value(prototype,flag,True):
        raise RuntimeError('This shader has no global adjustment layer')
    knobs={
        'Roughness Global Multiply Post-Bake':.93 if face else .905,
        'Specular Global Multiply Post-Bake':1.03 if face else 1.07,
        'Normal Global Strength Post-Bake':1.04 if face else 1.11,
        'Basecolor Global Value Post-Bake':.94 if face else .955,
    }
    for name,value in knobs.items():
        if not materials.set_material_instance_scalar_parameter_value(prototype,name,value):
            raise RuntimeError('Missing training parameter '+name)
    materials.update_material_instance(prototype)
    if not materials.get_material_instance_static_switch_parameter_value(prototype,flag):
        raise RuntimeError('Global layer was not enabled')
    if face and not materials.get_material_instance_static_switch_parameter_value(prototype,switch):
        raise RuntimeError('Portrait pore layer was disabled')
    for name,value in knobs.items():
        if abs(materials.get_material_instance_scalar_parameter_value(prototype,name)-value)>.0002:
            raise RuntimeError('Training parameter changed '+name)
    get=materials.get_material_instance_texture_parameter_value
    maps=materials.get_texture_parameter_names(skin)
    if any(get(skin,name)!=get(prototype,name) for name in maps):
        raise RuntimeError('Altered texture reference')
    if not assets.save_loaded_asset(prototype,False):
        raise RuntimeError('Unable to save training material')
    ue.log('MORI training skin '+dest_path+' checked '+str(len(maps))+' maps')


build()
game_skin(dest, base+'MI_Tideway_Face_VT',True)
body='/Game/MetaHumans/Daigo/Body/Materials/'
game_skin(body+'MI_Body_Baked_VT',body+'MI_Tideway_Body_VT',False)
