import fs from 'node:fs/promises';
import path from 'node:path';
import { createRequire } from 'node:module';
import { fileURLToPath } from 'node:url';
import { NodeIO } from '@gltf-transform/core';
import { ALL_EXTENSIONS } from '@gltf-transform/extensions';
import { metalRough, prune, uninstance, unpartition } from '@gltf-transform/functions';
import draco from 'draco3dgltf';
import { MeshoptDecoder } from 'meshoptimizer';
import { mat3, mat4, vec3 } from 'gl-matrix';
import sharp from 'sharp';

const here=path.dirname(fileURLToPath(import.meta.url));
const require=createRequire(import.meta.url);
const warnings=new Set();
const warn=(message)=>warnings.add(message);
let basisPromise;

async function basisModule() {
  if (!basisPromise) basisPromise=(async()=>{
    // Three.js distributes the Basis Universal transcoder as a UMD file.
    const dir=path.join(here,'node_modules/three/examples/jsm/libs/basis');
    const source=await fs.readFile(path.join(dir,'basis_transcoder.js'),'utf8');
    const module={exports:{}};
    new Function('module','exports','require','__dirname','__filename',source)(
      module,module.exports,require,dir,path.join(dir,'basis_transcoder.js'));
    const wasmBinary=await fs.readFile(path.join(dir,'basis_transcoder.wasm'));
    const basis=await module.exports({wasmBinary});
    basis.initializeBasis();
    return basis;
  })();
  return basisPromise;
}

async function decodeKTX(bytes) {
  const basis=await basisModule();
  const file=new basis.KTX2File(bytes);
  try {
    if (!file.isValid() || file.getFaces()!==1 || (file.getLayers()||1)!==1 || !file.startTranscoding())
      throw new Error('Only valid 2D Basis Universal KTX2 textures are supported');
    const width=file.getWidth(), height=file.getHeight();
    if (!width || !height || width>16384 || height>16384) throw new Error('KTX2 dimensions exceed preparation limits');
    const format=13; // Basis transcoder RGBA32
    const data=new Uint8Array(file.getImageTranscodedSizeInBytes(0,0,0,format));
    if (!file.transcodeImage(data,0,0,0,format,0,-1,-1)) throw new Error('KTX2 transcode failed');
    return {data,options:{raw:{width,height,channels:4}}};
  } finally { file.close(); file.delete(); }
}

async function prepareTextures(doc,limit) {
  for (const texture of doc.getRoot().listTextures()) {
    const bytes=texture.getImage();
    if (!bytes) throw new Error('Texture image data is missing');
    let image;
    if (texture.getMimeType()==='image/ktx2') {
      const decoded=await decodeKTX(bytes);
      image=sharp(decoded.data,decoded.options);
    } else {
      image=sharp(bytes,{limitInputPixels:268402689});
    }
    const png=await image.resize({width:limit,height:limit,fit:'inside',withoutEnlargement:true})
      .png().toBuffer();
    if (png.length>32*1024*1024) throw new Error('Prepared texture exceeds 32 MiB');
    texture.setImage(png).setMimeType('image/png').setURI('');
  }
}

function accessor(doc,buffer,type,array) {
  return doc.createAccessor().setType(type).setArray(array).setBuffer(buffer);
}
function element(a,i,n,defaultValue=0) {
  if (!a) return Array(n).fill(defaultValue);
  return a.getElement(i,Array(n).fill(0));
}
function unit(v) {
  const l=Math.hypot(...v);
  return l>1e-12?v.map(x=>x/l):[0,1,0];
}
function triangles(prim) {
  const pos=prim.getAttribute('POSITION');
  const idx=prim.getIndices();
  const count=idx?idx.getCount():pos.getCount();
  if (count>12000000) throw new Error('Primitive index count exceeds preparation limit');
  const get=i=>idx?idx.getScalar(i):i;
  const mode=prim.getMode(), out=[];
  if (mode===4) for(let i=0;i+2<count;i+=3) out.push(get(i),get(i+1),get(i+2));
  else if (mode===5) for(let i=0;i+2<count;i++)
    out.push(get(i+(i%2)),get(i+1-(i%2)),get(i+2));
  else if (mode===6) for(let i=1;i+1<count;i++) out.push(get(0),get(i),get(i+1));
  else { warn('Point and line primitives are skipped.'); return []; }
  return out;
}
function uvLayout(material) {
  const infos=material?[material.getBaseColorTextureInfo(),material.getNormalTextureInfo(),
    material.getMetallicRoughnessTextureInfo(),material.getOcclusionTextureInfo(),
    material.getEmissiveTextureInfo()].filter(Boolean):[];
  function layout(info) {
    const t=info?.getExtension('KHR_texture_transform');
    return {set:t?.getTexCoord()??info?.getTexCoord()??0,
      offset:t?.getOffset()??[0,0],scale:t?.getScale()??[1,1],rotation:t?.getRotation()??0};
  }
  const first=layout(infos[0]);
  if(infos.some(i=>JSON.stringify(layout(i))!==JSON.stringify(first)))
    warn('Material maps use different UV sets/transforms; the first map layout is used for all maps.');
  return first;
}
function skinMatrices(node) {
  const skin=node.getSkin(); if(!skin) return null;
  const inverse=mat4.invert(mat4.create(),node.getWorldMatrix());
  if(!inverse) throw new Error('Cannot bake a singular skinned node transform');
  const bind=skin.getInverseBindMatrices();
  return skin.listJoints().map((joint,i)=>{
    const ib=bind?element(bind,i,16):mat4.create();
    const m=mat4.multiply(mat4.create(),inverse,joint.getWorldMatrix());
    mat4.multiply(m,m,ib);
    const n=mat3.normalFromMat4(mat3.create(),m)??mat3.create();
    return {m,n};
  });
}
function bakePrimitive(doc,buffer,prim,node,skin) {
  const pos=prim.getAttribute('POSITION');
  if(!pos) throw new Error('Primitive has no POSITION');
  const faces=triangles(prim);
  if(!faces.length) return [];
  const count=pos.getCount();
  if(count>4000000) throw new Error('Primitive vertex count exceeds preparation limit');
  const normal=prim.getAttribute('NORMAL'), color=prim.getAttribute('COLOR_0');
  const layout=uvLayout(prim.getMaterial());
  const uv=prim.getAttribute('TEXCOORD_'+layout.set);
  if(!uv && prim.getMaterial() && [prim.getMaterial().getBaseColorTextureInfo(),
     prim.getMaterial().getNormalTextureInfo(),prim.getMaterial().getMetallicRoughnessTextureInfo(),
     prim.getMaterial().getOcclusionTextureInfo(),prim.getMaterial().getEmissiveTextureInfo()].some(Boolean))
    warn('A textured primitive has no requested UV set; a zero UV is used.');
  const targets=prim.listTargets();
  const weights=node.getWeights().length?node.getWeights():node.getMesh().getWeights();
  const influences=[0,1].map(i=>[prim.getAttribute('JOINTS_'+i),prim.getAttribute('WEIGHTS_'+i)]);
  const positions=new Float32Array(count*3), normals=new Float32Array(count*3);
  const uvs=new Float32Array(count*2), colors=color?new Float32Array(count*4):null;
  const cos=Math.cos(layout.rotation),sin=Math.sin(layout.rotation);
  for(let i=0;i<count;i++) {
    let p=element(pos,i,3), n=normal?element(normal,i,3):[0,0,0];
    for(let t=0;t<targets.length;t++) {
      const w=weights[t]??0; if(!w) continue;
      const dp=targets[t].getAttribute('POSITION'),dn=targets[t].getAttribute('NORMAL');
      if(dp) {const v=element(dp,i,3); p=p.map((x,k)=>x+w*v[k]);}
      if(dn) {const v=element(dn,i,3); n=n.map((x,k)=>x+w*v[k]);}
    }
    if(skin) {
      const sp=vec3.create(),sn=vec3.create(); let total=0;
      for(const [joints,weight] of influences) if(joints && weight) {
        const js=element(joints,i,4),ws=element(weight,i,4);
        for(let k=0;k<4;k++) if(ws[k]>0 && skin[js[k]]) {
          const joint=skin[js[k]],p1=vec3.transformMat4(vec3.create(),p,joint.m);
          const n1=vec3.transformMat3(vec3.create(),n,joint.n);
          vec3.scaleAndAdd(sp,sp,p1,ws[k]); vec3.scaleAndAdd(sn,sn,n1,ws[k]); total+=ws[k];
        }
      }
      if(total>0) { p=Array.from(vec3.scale(sp,sp,1/total)); n=Array.from(sn); }
    }
    positions.set(p,i*3); normals.set(unit(n),i*3);
    const tex=element(uv,i,2),u=tex[0]*layout.scale[0],v=tex[1]*layout.scale[1];
    uvs.set([layout.offset[0]+cos*u-sin*v,layout.offset[1]+sin*u+cos*v],i*2);
    if(colors) {
      const c=element(color,i,color.getType()==='VEC3'?3:4);
      colors.set([c[0],c[1],c[2],c[3]??1],i*4);
    }
  }
  if(!normal) {
    normals.fill(0);
    for(let i=0;i<faces.length;i+=3) {
      const [a,b,c]=faces.slice(i,i+3);
      if(a>=count || b>=count || c>=count) throw new Error('Invalid triangle index');
      const ab=vec3.subtract(vec3.create(),positions.subarray(b*3,b*3+3),positions.subarray(a*3,a*3+3));
      const ac=vec3.subtract(vec3.create(),positions.subarray(c*3,c*3+3),positions.subarray(a*3,a*3+3));
      const n=vec3.cross(vec3.create(),ab,ac);
      for(const v of [a,b,c]) for(let k=0;k<3;k++) normals[v*3+k]+=n[k];
    }
    for(let i=0;i<count;i++) normals.set(unit(Array.from(normals.subarray(i*3,i*3+3))),i*3);
  }
  const result=[];
  let remap=new Map(),indices=[],pout=[],nout=[],uout=[],cout=[];
  function flush() {
    if(!indices.length) return;
    const p=doc.createPrimitive().setMode(4).setMaterial(prim.getMaterial());
    p.setIndices(accessor(doc,buffer,'SCALAR',new Uint16Array(indices)));
    p.setAttribute('POSITION',accessor(doc,buffer,'VEC3',new Float32Array(pout)));
    p.setAttribute('NORMAL',accessor(doc,buffer,'VEC3',new Float32Array(nout)));
    p.setAttribute('TEXCOORD_0',accessor(doc,buffer,'VEC2',new Float32Array(uout)));
    if(colors) p.setAttribute('COLOR_0',accessor(doc,buffer,'VEC4',new Float32Array(cout)));
    result.push(p);
    remap=new Map(); indices=[]; pout=[]; nout=[]; uout=[]; cout=[];
  }
  for(let i=0;i<faces.length;i+=3) {
    const tri=faces.slice(i,i+3);
    if(remap.size+tri.filter(v=>!remap.has(v)).length>60000) flush();
    for(const v of tri) {
      if(!Number.isInteger(v) || v<0 || v>=count) throw new Error('Invalid triangle index');
      if(!remap.has(v)) {
        remap.set(v,remap.size);
        pout.push(...positions.subarray(v*3,v*3+3)); nout.push(...normals.subarray(v*3,v*3+3));
        uout.push(...uvs.subarray(v*2,v*2+2));
        if(colors) cout.push(...colors.subarray(v*4,v*4+4));
      }
      indices.push(remap.get(v));
    }
  }
  flush(); return result;
}

async function bakeScene(doc) {
  const root=doc.getRoot(),buffer=root.listBuffers()[0]??doc.createBuffer();
  if(root.listAnimations().length || root.listSkins().length)
    warn('Animation is not played. Skins and morphs are baked in the default pose.');
  const oldMeshes=root.listMeshes(),cache=new Map();
  for(const node of root.listNodes()) {
    const mesh=node.getMesh(); if(!mesh) continue;
    const needsPose=!!node.getSkin() || mesh.listPrimitives().some(p=>p.listTargets().length);
    let output=!needsPose?cache.get(mesh):null;
    if(!output) {
      output=doc.createMesh(mesh.getName());
      const skin=skinMatrices(node);
      for(const prim of mesh.listPrimitives())
        for(const p of bakePrimitive(doc,buffer,prim,node,skin)) output.addPrimitive(p);
      if(!needsPose) cache.set(mesh,output);
    }
    node.setMesh(output.listPrimitives().length?output:null).setSkin(null).setWeights([]);
  }
  for(const animation of root.listAnimations()) animation.dispose();
  for(const skin of root.listSkins()) skin.dispose();
  for(const mesh of oldMeshes) mesh.dispose();
  const keep=new Set(['KHR_materials_unlit','KHR_materials_emissive_strength']);
  for(const ext of root.listExtensionsUsed()) if(!keep.has(ext.extensionName)) {
    if(ext.extensionName.startsWith('KHR_materials_') && ext.extensionName!=='KHR_materials_variants')
      warn('Advanced material extension '+ext.extensionName+' is approximated by core PBR.');
    ext.dispose();
  }
  await doc.transform(prune({keepAttributes:true,keepSolidTextures:true,keepLeaves:true,keepExtras:true}));
}

function selectScene(doc) {
  const root=doc.getRoot();
  let scene=root.getDefaultScene()??root.listScenes()[0];
  if(!scene) {
    scene=doc.createScene();
    for(const node of root.listNodes()) if(!node.getParentNode()) scene.addChild(node);
  }
  root.setDefaultScene(scene);
  if(root.listScenes().length>1) {
    warn('Only the default scene is prepared.');
    for(const other of root.listScenes()) if(other!==scene) other.dispose();
  }
}

async function main() {
  const args=process.argv.slice(2);
  if(args.length<2) throw new Error('Usage: node prepare.mjs input.glb output.glb [--max-texture 2048]');
  const [input,output]=args;
  const i=args.indexOf('--max-texture'),limit=i<0?2048:Number(args[i+1]);
  if(!Number.isInteger(limit) || limit<64 || limit>2048) throw new Error('Texture limit must be 64 to 2048');
  if(path.resolve(input)===path.resolve(output)) throw new Error('Output must differ from input');
  const raw=await fs.readFile(input);
  if(raw.length<20 || raw.toString('ascii',0,4)!=='glTF' || raw.readUInt32LE(4)!==2)
    throw new Error('Expected a GLB 2.0 file');
  const json=JSON.parse(raw.toString('utf8',20,20+raw.readUInt32LE(12)));
  const known=new Set(ALL_EXTENSIONS.map(e=>e.EXTENSION_NAME));
  for(const ext of json.extensionsRequired??[]) if(!known.has(ext))
    throw new Error('Unsupported required extension '+ext);
  for(const ext of json.extensionsUsed??[]) if(!known.has(ext))
    warn('Unknown optional extension '+ext+' is ignored.');
  await MeshoptDecoder.ready;
  const io=new NodeIO().registerExtensions(ALL_EXTENSIONS).registerDependencies({
    'draco3d.decoder':await draco.createDecoderModule(),
    'meshopt.decoder':MeshoptDecoder
  });
  const doc=await io.read(input);
  selectScene(doc);
  await doc.transform(uninstance(),metalRough());
  await prepareTextures(doc,limit);
  await bakeScene(doc);
  await doc.transform(unpartition());
  const result=await io.writeBinary(doc);
  if(result.length>256*1024*1024) throw new Error('Prepared GLB exceeds the 256 MiB runtime limit');
  await fs.writeFile(output,result,{flag:'wx'});
  for(const message of warnings) console.warn('Note: '+message);
  console.log('Prepared '+output+' ('+result.length+' bytes)');
}
main().catch(error=>{console.error('GLB preparation failed: '+error.message);process.exitCode=1;});
