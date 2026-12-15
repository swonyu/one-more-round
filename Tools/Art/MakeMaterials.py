"""Unreal Editor commandlet for the game's real-time surface library."""
import os
import runpy
from pathlib import Path
import unreal as u
lib=u.MaterialEditingLibrary
assets=u.EditorAssetLibrary
tools=u.AssetToolsHelpers.get_asset_tools()
library='/Game/Materials'
assets.make_directory(library)
folder=Path(os.environ['ROUND_PACKED'])
here=Path(__file__).resolve().parent
def info(message):u.log('TIDEWAY '+message)
def texture(name,is_color):
    key=library+'/'+name
    if not assets.does_asset_exist(key) or os.environ.get('ROUND_REPACK')=='1':
        job=u.AssetImportTask()
        for k,v in [('filename',str(folder/(name+'.png'))),('automated',True),('destination_path',library),('destination_name',name),('replace_existing',True),('save',True)]:
            job.set_editor_property(k,v)
        tools.import_asset_tasks([job])
    out=assets.load_asset(key)
    if not out:raise RuntimeError('Missing '+name)
    out.set_editor_property('srgb',is_color)
    out.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_BC7 if is_color else u.TextureCompressionSettings.TC_MASKS)
    out.set_editor_property('never_stream',True)
    out.set_editor_property('virtual_texture_streaming',False)
    assets.save_loaded_asset(out,False)
    info('Texture '+key)
    return out
textures={k:texture(k,k=='Faces') for k in ('Finish','Relief','Faces','Pores')}
def material(name,skin):
    mat=assets.load_asset(library+'/'+name) if assets.does_asset_exist(library+'/'+name) else tools.create_asset(name,library,u.Material,u.MaterialFactoryNew())
    lib.delete_all_material_expressions(mat)
    mat.set_editor_property('two_sided',True)
    mat.set_editor_property('shading_model',u.MaterialShadingModel.MSM_PREINTEGRATED_SKIN if skin else u.MaterialShadingModel.MSM_DEFAULT_LIT)
    def node(kind,x,y,**attrs):
        exp=lib.create_material_expression(mat,getattr(u,'MaterialExpression'+kind),x,y)
        for k,v in attrs.items(): exp.set_editor_property(k,v)
        return exp
    def wire(a,b,to,port=''):
        if not lib.connect_material_expressions(a,port,b,to):raise RuntimeError('Cannot connect '+to+' using '+port)
    data={'Anchor':node('TextureCoordinate',-1230,-680,coordinate_index=0),
          'PageData':node('TextureCoordinate',-1230,-490,coordinate_index=1),
          'Tags':node('TextureCoordinate',-1230,-300,coordinate_index=2),
          'Pigment':node('VertexColor',-1230,-80)}
    cam=node('CameraPositionWS',-1610,140)
    world=node('WorldPosition',-1610,310)
    dist=node('Distance',-1230,200)
    wire(cam,dist,'A')
    wire(world,dist,'B')
    data['CamRange']=dist
    data['SiteCM']=world
    data['HarborExposure']=node('ScalarParameter',-1230,308,parameter_name='HarborExposure',
                                default_value=0.0,use_custom_primitive_data=True,primitive_data_index=0)
    for j,(n,tex) in enumerate(textures.items()):
        sample=u.MaterialSamplerType.SAMPLERTYPE_COLOR if n=='Faces' else u.MaterialSamplerType.SAMPLERTYPE_MASKS
        data[n]=node('TextureObjectParameter',-1230,420+j*265,parameter_name=n,texture=tex,sampler_type=sample)
    pins=[]
    for n in data:
        param=u.CustomInput()
        param.set_editor_property('input_name',n)
        pins.append(param)
    outputs=[]
    links={'GlossValue':('ROUGHNESS',1),'MetalValue':('METALLIC',1),'TangentDetail':('NORMAL',3),'Occluded':('AMBIENT_OCCLUSION',1),'Emission':('EMISSIVE_COLOR',3),'Tissue':('SUBSURFACE_COLOR',3)}
    for key,(which,size) in links.items():
        slot=u.CustomOutput()
        slot.set_editor_property('output_name',key)
        slot.set_editor_property('output_type',getattr(u.CustomMaterialOutputType,'CMOT_FLOAT'+str(size)))
        outputs.append(slot)
    shader=node('Custom',-640,-30,description='Tideway surface response',inputs=pins,additional_outputs=outputs,code=(here/'Tideway.ush').read_text(),output_type=u.CustomMaterialOutputType.CMOT_FLOAT3)
    info('Input list '+str(lib.get_material_expression_input_names(shader)))
    info('Output list '+str(lib.get_material_expression_output_names(shader)))
    for k,v in data.items():wire(v,shader,k)
    for key,(which,size) in {'':('BASE_COLOR',3),**links}.items():
        if key=='Tissue' and not skin:continue
        if not lib.connect_material_property(shader,key,getattr(u.MaterialProperty,'MP_'+which)):raise RuntimeError('Cannot route '+key+' to '+which)
    lib.recompile_material(mat)
    if not assets.save_loaded_asset(mat,False):raise RuntimeError('Unable to save '+name)
    info('Saved '+name)
material('M_Tideway',False)
material('M_Fighter',True)
runpy.run_path(str(here / 'HarborSky.py'))
runpy.run_path(str(here / 'MoriSkin.py'))
info('FINISHED')
