import fs from 'node:fs/promises';
import path from 'node:path';
import { execFileSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import assert from 'node:assert/strict';
import { Document, NodeIO } from '@gltf-transform/core';
import { ALL_EXTENSIONS, EXTTextureAVIF, EXTTextureWebP, KHRTextureBasisu, KHRTextureTransform } from '@gltf-transform/extensions';
import { draco as compressDraco, meshopt } from '@gltf-transform/functions';
import draco from 'draco3dgltf';
import { MeshoptEncoder, MeshoptDecoder } from 'meshoptimizer';
import sharp from 'sharp';

const here=path.dirname(fileURLToPath(import.meta.url));
const parent=path.resolve(process.argv[2]??'build/glb-tests');
await fs.mkdir(parent,{recursive:true});
const out=await fs.mkdtemp(path.join(parent,'run-'));
await MeshoptEncoder.ready; await MeshoptDecoder.ready;
const io=new NodeIO().registerExtensions(ALL_EXTENSIONS).registerDependencies({
  'draco3d.encoder':await draco.createEncoderModule(),
  'draco3d.decoder':await draco.createDecoderModule(),
  'meshopt.encoder':MeshoptEncoder,'meshopt.decoder':MeshoptDecoder
});
function fixture() {
  const d=new Document(), b=d.createBuffer();
  const acc=(type,values)=>d.createAccessor().setType(type).setArray(values).setBuffer(b);
  const p=d.createPrimitive().setAttribute('POSITION',acc('VEC3',new Float32Array([0,0,0,1,0,0,0,1,0])))
    .setAttribute('NORMAL',acc('VEC3',new Float32Array([0,0,1,0,0,1,0,0,1])))
    .setAttribute('TEXCOORD_0',acc('VEC2',new Float32Array([0,0,1,0,0,1])))
    .setIndices(acc('SCALAR',new Uint16Array([0,1,2])));
  const mesh=d.createMesh().addPrimitive(p),node=d.createNode().setMesh(mesh);
  d.getRoot().setDefaultScene(d.createScene().addChild(node));
  return {d,b,acc,p,mesh,node};
}
async function check(name,d) {
  const source=path.join(out,name+'.glb'),target=path.join(out,name+'-prepared.glb');
  await io.write(source,d);
  execFileSync(process.execPath,[path.join(here,'prepare.mjs'),source,target],{stdio:'inherit'});
  const result=await io.read(target);
  assert.equal(result.getRoot().listSkins().length,0);
  assert.equal(result.getRoot().listAnimations().length,0);
  for(const mesh of result.getRoot().listMeshes()) for(const p of mesh.listPrimitives()) {
    assert.ok(p.getAttribute('POSITION')); assert.ok(p.getAttribute('NORMAL'));
    assert.ok(p.getAttribute('TEXCOORD_0')); assert.ok(p.getIndices());
  }
  return result;
}
{
  const {d,p}=fixture();
  const rgb=sharp({create:{width:8,height:8,channels:3,background:{r:70,g:120,b:180}}});
  const image=await rgb.avif().toBuffer();
  const texture=d.createTexture().setImage(image).setMimeType('image/avif');
  d.createExtension(EXTTextureAVIF).setRequired(true);
  p.setMaterial(d.createMaterial().setBaseColorTexture(texture));
  const result=await check('avif',d);
  assert.equal(result.getRoot().listTextures()[0].getMimeType(),'image/png');
}
{
  const {d}=fixture(); await d.transform(compressDraco()); await check('draco',d);
}
{
  const {d}=fixture(); await d.transform(meshopt({encoder:MeshoptEncoder})); await check('meshopt',d);
}
{
  const {d,p}=fixture();
  p.setAttribute('TEXCOORD_1',p.getAttribute('TEXCOORD_0'))
    .setAttribute('NORMAL',null).setAttribute('TEXCOORD_0',null);
  const image=await sharp({create:{width:8,height:8,channels:4,background:{r:80,g:140,b:220,alpha:0.5}}}).webp().toBuffer();
  const texture=d.createTexture().setImage(image).setMimeType('image/webp');
  d.createExtension(EXTTextureWebP).setRequired(true);
  const mat=d.createMaterial().setBaseColorTexture(texture).setAlphaMode('MASK').setDoubleSided(true);
  const transform=d.createExtension(KHRTextureTransform).createTransform()
    .setOffset([0.2,0.3]).setTexCoord(1);
  mat.getBaseColorTextureInfo().setExtension('KHR_texture_transform',transform);
  p.setMaterial(mat);
  const result=await check('webp-missing-normals-alpha',d);
  assert.equal(result.getRoot().listTextures()[0].getMimeType(),'image/png');
  assert.equal(result.getRoot().listMaterials()[0].getAlphaMode(),'MASK');
  assert.equal(result.getRoot().listMaterials()[0].getDoubleSided(),true);
  const uv=result.getRoot().listMeshes()[0].listPrimitives()[0].getAttribute('TEXCOORD_0').getElement(0,[]);
  assert.ok(Math.abs(uv[0]-0.2)<0.001 && Math.abs(uv[1]-0.3)<0.001);
}
{
  const {d,acc,p,node}=fixture();
  const joint=d.createNode().setTranslation([1,0,0]);
  d.getRoot().getDefaultScene().addChild(joint);
  node.setSkin(d.createSkin().addJoint(joint));
  p.setAttribute('JOINTS_0',acc('VEC4',new Uint16Array(12)));
  p.setAttribute('WEIGHTS_0',acc('VEC4',new Float32Array([1,0,0,0,1,0,0,0,1,0,0,0])));
  const target=d.createPrimitiveTarget().setAttribute('POSITION',acc('VEC3',new Float32Array([0,0,1,0,0,1,0,0,1])));
  p.addTarget(target); node.setWeights([0.5]);
  const result=await check('skin-morph',d);
  const pos=result.getRoot().listMeshes()[0].listPrimitives()[0].getAttribute('POSITION');
  const v=pos.getElement(0,[]);
  assert.ok(Math.abs(v[0]-1)<0.001 && Math.abs(v[2]-0.5)<0.001);
}
if(process.argv[3]) {
  const {d,p}=fixture();
  const texture=d.createTexture().setImage(await fs.readFile(process.argv[3])).setMimeType('image/ktx2');
  d.createExtension(KHRTextureBasisu).setRequired(true);
  p.setMaterial(d.createMaterial().setBaseColorTexture(texture));
  const result=await check('basis-ktx2',d);
  assert.equal(result.getRoot().listTextures()[0].getMimeType(),'image/png');
}
console.log('GLB preparation tests passed.');
