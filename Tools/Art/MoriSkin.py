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


build()
