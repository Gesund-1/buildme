/* Minimal offline XLSX reader/writer for MySuite Finance.
   Writes standards-compliant OOXML workbooks and reads ZIP/DEFLATE XLSX files. */
(function(g){
'use strict';
const enc=new TextEncoder(), dec=new TextDecoder();
const u16=(n)=>[n&255,(n>>>8)&255], u32=(n)=>[n&255,(n>>>8)&255,(n>>>16)&255,(n>>>24)&255];
function crc32(a){let c=-1;for(let i=0;i<a.length;i++){c^=a[i];for(let j=0;j<8;j++)c=(c>>>1)^((c&1)?0xedb88320:0)}return(c^-1)>>>0}
function concat(parts){let n=parts.reduce((s,p)=>s+p.length,0),o=new Uint8Array(n),at=0;for(const p of parts){o.set(p,at);at+=p.length}return o}
function zipStore(files){
 let locals=[],centrals=[],offset=0;
 for(const [name,content] of Object.entries(files)){
  const nb=enc.encode(name), data=typeof content==='string'?enc.encode(content):content, crc=crc32(data);
  const local=concat([new Uint8Array([0x50,0x4b,3,4]),new Uint8Array(u16(20)),new Uint8Array(u16(0)),new Uint8Array(u16(0)),new Uint8Array(u16(0)),new Uint8Array(u16(0)),new Uint8Array(u32(crc)),new Uint8Array(u32(data.length)),new Uint8Array(u32(data.length)),new Uint8Array(u16(nb.length)),new Uint8Array(u16(0)),nb,data]);
  const central=concat([new Uint8Array([0x50,0x4b,1,2]),new Uint8Array(u16(20)),new Uint8Array(u16(20)),new Uint8Array(u16(0)),new Uint8Array(u16(0)),new Uint8Array(u16(0)),new Uint8Array(u16(0)),new Uint8Array(u32(crc)),new Uint8Array(u32(data.length)),new Uint8Array(u32(data.length)),new Uint8Array(u16(nb.length)),new Uint8Array(u16(0)),new Uint8Array(u16(0)),new Uint8Array(u16(0)),new Uint8Array(u16(0)),new Uint8Array(u32(0)),new Uint8Array(u32(offset)),nb]);
  locals.push(local);centrals.push(central);offset+=local.length;
 }
 const cd=concat(centrals), body=concat(locals);
 const end=concat([new Uint8Array([0x50,0x4b,5,6]),new Uint8Array(u16(0)),new Uint8Array(u16(0)),new Uint8Array(u16(centrals.length)),new Uint8Array(u16(centrals.length)),new Uint8Array(u32(cd.length)),new Uint8Array(u32(body.length)),new Uint8Array(u16(0))]);
 return concat([body,cd,end]);
}
function xml(s){return String(s??'').replace(/&/g,'&amp;').replace(/</g,'&lt;').replace(/>/g,'&gt;').replace(/"/g,'&quot;').replace(/'/g,'&apos;')}
function colName(n){let s='';for(n++;n;n=Math.floor((n-1)/26))s=String.fromCharCode(65+(n-1)%26)+s;return s}
function sheetXml(rows){
 return `<?xml version="1.0" encoding="UTF-8" standalone="yes"?><worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><sheetData>${rows.map((r,ri)=>`<row r="${ri+1}">${r.map((v,ci)=>{const ref=colName(ci)+(ri+1);if(typeof v==='number'&&Number.isFinite(v))return `<c r="${ref}"><v>${v}</v></c>`;return `<c r="${ref}" t="inlineStr"><is><t xml:space="preserve">${xml(v)}</t></is></c>`}).join('')}</row>`).join('')}</sheetData></worksheet>`;
}
function write(workbook){
 const names=Object.keys(workbook), files={
 '[Content_Types].xml':`<?xml version="1.0" encoding="UTF-8" standalone="yes"?><Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="xml" ContentType="application/xml"/><Override PartName="/xl/workbook.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/>${names.map((_,i)=>`<Override PartName="/xl/worksheets/sheet${i+1}.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/>`).join('')}</Types>`,
 '_rels/.rels':'<?xml version="1.0" encoding="UTF-8" standalone="yes"?><Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="xl/workbook.xml"/></Relationships>',
 'xl/workbook.xml':`<?xml version="1.0" encoding="UTF-8" standalone="yes"?><workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships"><sheets>${names.map((n,i)=>`<sheet name="${xml(n)}" sheetId="${i+1}" r:id="rId${i+1}"/>`).join('')}</sheets></workbook>`,
 'xl/_rels/workbook.xml.rels':`<?xml version="1.0" encoding="UTF-8" standalone="yes"?><Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">${names.map((_,i)=>`<Relationship Id="rId${i+1}" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" Target="worksheets/sheet${i+1}.xml"/>`).join('')}</Relationships>`
 };
 names.forEach((n,i)=>files[`xl/worksheets/sheet${i+1}.xml`]=sheetXml(workbook[n]));
 return zipStore(files);
}
async function inflateRaw(bytes){
 if(typeof DecompressionStream==='undefined')throw Error('WebView tidak mendukung pembacaan kompresi XLSX. Perbarui Android System WebView.');
 const ds=new DecompressionStream('deflate-raw'), writer=ds.writable.getWriter();writer.write(bytes);writer.close();return new Uint8Array(await new Response(ds.readable).arrayBuffer());
}
async function unzip(buf){
 const b=new Uint8Array(buf),v=new DataView(buf), files={};let eocd=-1;
 for(let i=b.length-22;i>=Math.max(0,b.length-65558);i--)if(v.getUint32(i,true)===0x06054b50){eocd=i;break}
 if(eocd<0)throw Error('Struktur ZIP XLSX tidak valid.');
 const count=v.getUint16(eocd+10,true);let p=v.getUint32(eocd+16,true);
 for(let i=0;i<count;i++){
  if(v.getUint32(p,true)!==0x02014b50)throw Error('Daftar file XLSX rusak.');
  const method=v.getUint16(p+10,true),csize=v.getUint32(p+20,true),nlen=v.getUint16(p+28,true),elen=v.getUint16(p+30,true),clen=v.getUint16(p+32,true),lo=v.getUint32(p+42,true),name=dec.decode(b.slice(p+46,p+46+nlen));
  const ln=v.getUint16(lo+26,true),le=v.getUint16(lo+28,true),start=lo+30+ln+le,raw=b.slice(start,start+csize);
  files[name]=method===0?raw:method===8?await inflateRaw(raw):(()=>{throw Error('Metode kompresi XLSX tidak didukung: '+method)})();
  p+=46+nlen+elen+clen;
 }
 return files;
}
function parseXml(s){const d=new DOMParser().parseFromString(s,'application/xml');if(d.querySelector('parsererror'))throw Error('XML di dalam file Excel rusak.');return d}
function normPath(base,target){const a=(base+'/'+target).split('/'),o=[];for(const x of a){if(!x||x==='.')continue;if(x==='..')o.pop();else o.push(x)}return o.join('/')}
async function read(file){
 const files=await unzip(await file.arrayBuffer());
 const wb=files['xl/workbook.xml'];if(!wb)throw Error('Workbook Excel tidak ditemukan.');
 const doc=parseXml(dec.decode(wb)), relDoc=parseXml(dec.decode(files['xl/_rels/workbook.xml.rels']||new Uint8Array()));
 const rels={};[...relDoc.getElementsByTagName('Relationship')].forEach(r=>rels[r.getAttribute('Id')]=r.getAttribute('Target'));
 let shared=[];if(files['xl/sharedStrings.xml']){const sd=parseXml(dec.decode(files['xl/sharedStrings.xml']));shared=[...sd.getElementsByTagName('si')].map(si=>[...si.getElementsByTagName('t')].map(t=>t.textContent).join(''))}
 const sheets={};
 for(const sh of [...doc.getElementsByTagName('sheet')]){
  const name=sh.getAttribute('name'),rid=sh.getAttributeNS('http://schemas.openxmlformats.org/officeDocument/2006/relationships','id')||sh.getAttribute('r:id'),target=rels[rid];if(!target)continue;
  const path=target.startsWith('/')?target.slice(1):normPath('xl',target),data=files[path];if(!data)continue;
  const sd=parseXml(dec.decode(data)),rows=[];
  for(const row of [...sd.getElementsByTagName('row')]){
   const vals=[];for(const c of [...row.children].filter(x=>x.localName==='c')){
    const ref=c.getAttribute('r')||'A1',letters=(ref.match(/[A-Z]+/i)||['A'])[0].toUpperCase();let ci=0;for(const ch of letters)ci=ci*26+ch.charCodeAt(0)-64;ci--;
    const t=c.getAttribute('t'),v=c.getElementsByTagName('v')[0]?.textContent??'',inline=c.getElementsByTagName('t');
    let value=t==='s'?shared[Number(v)]??'':t==='inlineStr'?[...inline].map(x=>x.textContent).join(''):t==='b'?v==='1':v;
    vals[ci]=value;
   }rows.push(vals.map(x=>x??''));
  }sheets[name]=rows;
 }
 return sheets;
}
g.FinanceXLSX={write,read};
})(window);
