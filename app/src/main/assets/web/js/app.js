const $=s=>document.querySelector(s), money=n=>new Intl.NumberFormat('id-ID',{style:'currency',currency:'IDR',maximumFractionDigits:0}).format(Number(n)||0);
const TYPES={income:'Pemasukan',expense:'Pengeluaran',debt:'Utang bertambah',debt_payment:'Pembayaran utang',saving_deposit:'Setoran tabungan',saving_withdrawal:'Penarikan tabungan'};
async function api(url,opt={}){const r=await fetch(url,{headers:{'Content-Type':'application/json'},...opt});const d=await r.json();if(!r.ok||d.ok===false)throw Error(d.error||'Permintaan gagal');return d}
function toast(t,error=false){const e=$('#toast');e.textContent=t;e.className='show'+(error?' error':'');clearTimeout(toast.timer);toast.timer=setTimeout(()=>e.className='',2800)}
function safe(s){return String(s??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]))}
function date(s){return s?new Date(s.replace(' ','T')).toLocaleString('id-ID',{day:'2-digit',month:'short',year:'numeric',hour:'2-digit',minute:'2-digit'}):'-'}
function toLocalInput(s){const d=new Date(s.replace(' ','T'));const pad=n=>String(n).padStart(2,'0');return `${d.getFullYear()}-${pad(d.getMonth()+1)}-${pad(d.getDate())}T${pad(d.getHours())}:${pad(d.getMinutes())}`}
function status(p){return p>=80?'danger':p>=65?'warning':'safe'}
function statusText(p){return p>=80?'Kritis · sisa 20% atau kurang':p>=65?'Hampir habis':'Aman'}
function page(p){document.querySelectorAll('.page').forEach(x=>x.classList.add('hide'));const target=$('#'+p);if(!target)return;target.classList.remove('hide');document.querySelectorAll('.nav').forEach(x=>x.classList.toggle('active',x.dataset.page===p));$('#title').textContent=({dashboard:'Dash',catat:'Catat',tabel:'Tabel',analytics:'Analitik',budget:'Budget',logs:'Log'})[p]||p;$('#subtitle').textContent=({dashboard:'Ringkasan kondisi keuangan',catat:'Input transaksi manual',tabel:'Riwayat dan pengelolaan transaksi',analytics:'Grafik perkembangan keuangan',budget:'Batas pengeluaran harian, mingguan, dan bulanan',logs:'Terminal riwayat aktivitas'})[p]||'';if(p==='tabel')loadTransactions();if(p==='analytics')loadAnalytics().catch(e=>toast('Gagal memuat analitik: '+e.message,true));if(p==='budget')loadBudgets().catch(e=>toast('Gagal memuat budget: '+e.message,true));if(p==='logs')loadLogs();$('.sidebar').classList.remove('open')}
document.querySelectorAll('.nav').forEach(x=>x.onclick=()=>page(x.dataset.page));document.querySelectorAll('[data-go]').forEach(x=>x.onclick=()=>page(x.dataset.go));$('#menu').onclick=()=>$('.sidebar').classList.toggle('open');
function progressHTML(label,used,limit){const p=limit?Math.round(used/limit*100):0,cl=status(p);return `<div class="budgetline ${cl}"><div class="between"><b>${safe(label)}</b><span class="statuspill ${cl}">${limit?statusText(p):'Belum diatur'}</span></div><div class="between budgetnumbers"><small>${money(used)} / ${limit?money(limit):'—'}</small><b>${limit?p+'%':'—'}</b></div><div class="track"><i class="${cl}" style="width:${Math.min(100,p)}%"></i></div><small class="budgetremain">${limit?'Sisa '+money(Math.max(0,limit-used)):'Tetapkan batas untuk memantau'}</small></div>`}
async function loadDashboard(){const s=await api('/api/summary');const d=s.data;$('#balance').textContent=money(d.balance);$('#income').textContent=money(d.income);$('#expense').textContent=money(d.expense);$('#debt').textContent=money(d.debt);$('#saving').textContent=money(d.savings)}
function accountOf(type){return type==='income'||type==='expense'?'cash':type==='saving_deposit'||type==='saving_withdrawal'?'vault':'debt'}
function signOf(type){return ['income','saving_deposit','debt'].includes(type)?'+':'-'}
function typeOf(account,sign){return account==='cash'?(sign==='+'?'income':'expense'):account==='vault'?(sign==='+'?'saving_deposit':'saving_withdrawal'):(sign==='+'?'debt':'debt_payment')}
function directionClass(account,sign){return account==='debt'?(sign==='+'?'dir-debt-plus':'dir-debt-minus'):(sign==='+'?'dir-plus':'dir-minus')}
function render(rows,target,actions){target.innerHTML=rows.length?rows.map(r=>{const account=accountOf(r.type),sign=signOf(r.type),label=account==='debt'?'Debt':account==='vault'?'Vault':'Cash';return `<tr><td class="idcell">#${r.id}</td><td><span class="typepill ${account}">${label}</span></td><td><b class="direction ${directionClass(account,sign)}">${sign}</b></td><td>${date(r.created_at)}</td><td class="right">${money(r.amount)}</td><td class="desc-cell"><b>${safe(r.description)}</b><small>${safe(r.category)}</small></td>${actions?`<td class="right actions"><button class="editbtn" data-edit="${r.id}">Edit</button><button class="deletebtn" data-del="${r.id}">Hapus</button></td>`:''}</tr>`}).join(''):'<tr><td colspan="7" class="emptycell">Belum ada transaksi.</td></tr>'}
async function loadTransactions(){const q=encodeURIComponent($('#search').value||''),type=$('#filter').value,d=await api('/api/transactions?limit=500&q='+q+'&type='+type);render(d.data,$('#rows'),true);$('#rowcount').textContent=`${d.data.length} transaksi ditampilkan`}
$('#search').oninput=()=>loadTransactions().catch(e=>toast(e.message,true));$('#filter').onchange=()=>loadTransactions().catch(e=>toast(e.message,true));
$('#rows').onclick=async e=>{const edit=e.target.closest('[data-edit]'),del=e.target.closest('[data-del]');if(edit){const id=Number(edit.dataset.edit),r=(await api('/api/transactions?limit=500')).data.find(x=>x.id===id);if(!r)return toast('Transaksi tidak ditemukan.',true);$('#editid').value=id;$('#editsign').value=signOf(r.type);$('#editaccount').value=accountOf(r.type);$('#editdesc').value=r.description;$('#editamount').value=r.amount;$('#editdate').value=toLocalInput(r.created_at);$('#editmodal').classList.remove('hide');return}if(del){const id=del.dataset.del;if(!confirm(`Hapus transaksi #${id}?`))return;try{await api('/api/transactions/'+id,{method:'DELETE'});toast('Transaksi dihapus');await loadTransactions();await loadDashboard();if(!$('#analytics').classList.contains('hide'))await loadAnalytics();if(!$('#logs').classList.contains('hide'))await loadLogs();}catch(x){toast(x.message,true)}}};
$('#editform').onsubmit=async e=>{e.preventDefault();const id=$('#editid').value;try{await api('/api/transactions/'+id,{method:'PUT',body:JSON.stringify({sign:$('#editsign').value,account:$('#editaccount').value,description:$('#editdesc').value,amount:Number($('#editamount').value),created_at:$('#editdate').value})});$('#editmodal').classList.add('hide');toast('Perubahan transaksi disimpan');await loadTransactions();await loadDashboard();if(!$('#budget').classList.contains('hide'))await loadBudgets();if(!$('#analytics').classList.contains('hide'))await loadAnalytics();if(!$('#logs').classList.contains('hide'))await loadLogs()}catch(x){toast(x.message,true)}};$('#canceledit').onclick=()=>$('#editmodal').classList.add('hide');$('#canceledit2').onclick=()=>$('#editmodal').classList.add('hide');
// Pencatatan transaksi dilakukan melalui form manual.
function localDateTimeValue(){const d=new Date(),p=n=>String(n).padStart(2,'0');return `${d.getFullYear()}-${p(d.getMonth()+1)}-${p(d.getDate())}T${p(d.getHours())}:${p(d.getMinutes())}`}
$('#manualdate').value=localDateTimeValue();
$('#manualform').onsubmit=async e=>{e.preventDefault();const f=e.target,payload={created_at:f.elements.created_at.value,sign:f.elements.sign.value,account:f.elements.account.value,amount:Number(f.elements.amount.value),description:f.elements.description.value.trim()};try{const result=await api('/api/transactions/manual',{method:'POST',body:JSON.stringify(payload)});toast('Transaksi manual berhasil disimpan');f.reset();$('#manualdate').value=localDateTimeValue();await loadTransactions();await loadDashboard();if(!$('#analytics').classList.contains('hide'))await loadAnalytics();if(!$('#budget').classList.contains('hide'))await loadBudgets();if(!$('#logs').classList.contains('hide'))await loadLogs()}catch(err){toast(err.message,true)}};
async function loadLogs(){const d=await api('/api/logs?limit=500'),el=$('#loglist');el.innerHTML=`<div class="terminalbar"><span></span><span></span><span></span><b>finance-manager :: activity.log</b></div><div class="terminalbody"><div class="terminal-line terminal-muted">[SYSTEM] ${safe(new Date().toLocaleString('id-ID'))} · log stream initialized</div>`+(d.data.length?d.data.map(x=>`<div class="terminal-entry"><span class="terminal-time">[${safe(x.created_at)}]</span><span class="terminal-tag ${safe(x.action.toLowerCase())}">${safe(x.action.toUpperCase())}</span><span class="terminal-source">${safe(x.source)}</span><span class="terminal-message">${safe(x.description)}</span><span class="terminal-id">L${x.id}${x.transaction_id?' · T'+x.transaction_id:''}</span></div>`).join(''):'<div class="terminal-line terminal-muted">[INFO] Belum ada aktivitas tersimpan.</div>')+`<div class="terminal-line terminal-cursor">_</div></div>`}
$('#refreshlogs').onclick=()=>loadLogs().catch(e=>toast(e.message,true));

async function loadBudgets(){
  const d=await api('/api/budgets');
  const form=$('#budgetform');
  for(const key of ['daily','weekly','monthly']){
    form.elements[key].value=d.data[key]||0;
  }
  const labels={daily:'Anggaran harian',weekly:'Anggaran mingguan',monthly:'Anggaran bulanan'};
  $('#budgetdetails').innerHTML=['daily','weekly','monthly']
    .map(key=>progressHTML(labels[key],d.spent[key],d.data[key]))
    .join('');
}
$('#budgetform').onsubmit=async event=>{
  event.preventDefault();
  const form=event.target;
  const payload={
    daily:Number(form.elements.daily.value),
    weekly:Number(form.elements.weekly.value),
    monthly:Number(form.elements.monthly.value)
  };
  try{
    await api('/api/budgets',{method:'PUT',body:JSON.stringify(payload)});
    toast('Budget harian, mingguan, dan bulanan disimpan');
    await loadBudgets();
    await loadDashboard();
  }catch(error){toast(error.message,true)}
};

// Mesin kalkulator lama dihapus agar tidak ada dua implementasi yang saling tumpang tindih.

// Grafik SVG dibuat dari data API; tidak membutuhkan library eksternal.
const CHART_COLORS={a:'#20a879',b:'#e05268'};
function compactMoney(v){const n=Number(v)||0;if(n>=1e9)return (n/1e9).toLocaleString('id-ID',{maximumFractionDigits:1})+'M';if(n>=1e6)return (n/1e6).toLocaleString('id-ID',{maximumFractionDigits:1})+'jt';if(n>=1e3)return (n/1e3).toLocaleString('id-ID',{maximumFractionDigits:0})+'k';return String(n)}
function renderLineChart(target,labels,first,second,firstName,secondName){
  const width=720,height=270,left=58,right=18,top=18,bottom=48,plotW=width-left-right,plotH=height-top-bottom;
  const values=[...first,...second].map(v=>Number(v)||0),max=Math.max(1,...values),niceMax=Math.ceil(max/(Math.pow(10,Math.floor(Math.log10(max)))*0.25))*(Math.pow(10,Math.floor(Math.log10(max)))*0.25);
  const x=i=>left+(labels.length<=1?plotW/2:i*plotW/(labels.length-1)),y=v=>top+plotH-(Math.max(0,Number(v)||0)/niceMax)*plotH;
  const path=arr=>arr.map((v,i)=>(i?'L':'M')+x(i).toFixed(1)+','+y(v).toFixed(1)).join(' ');
  const ticks=4;let grid='';for(let i=0;i<=ticks;i++){const val=niceMax*i/ticks,yy=y(val);grid+=`<line x1="${left}" y1="${yy}" x2="${width-right}" y2="${yy}" stroke="#e9edf2" stroke-dasharray="3 4"/><text x="${left-9}" y="${yy+4}" text-anchor="end" fill="#8793a2" font-size="11">${compactMoney(val)}</text>`}
  const step=Math.max(1,Math.ceil(labels.length/7));let xlabels='';labels.forEach((label,i)=>{if(i%step===0||i===labels.length-1)xlabels+=`<text x="${x(i)}" y="${height-18}" text-anchor="middle" fill="#8793a2" font-size="10">${safe(label)}</text>`});
  const dots=(arr,color)=>arr.map((v,i)=>`<circle cx="${x(i)}" cy="${y(v)}" r="3.8" fill="${color}" stroke="white" stroke-width="2"><title>${safe(labels[i])}: ${money(v)}</title></circle>`).join('');
  target.innerHTML=`<svg class="analytics-svg" viewBox="0 0 ${width} ${height}" role="img" aria-label="Grafik garis ${safe(firstName)} dan ${safe(secondName)}"><g>${grid}</g><path d="${path(first)}" fill="none" stroke="${CHART_COLORS.a}" stroke-width="3" stroke-linecap="round" stroke-linejoin="round"/><path d="${path(second)}" fill="none" stroke="${CHART_COLORS.b}" stroke-width="3" stroke-linecap="round" stroke-linejoin="round"/>${dots(first,CHART_COLORS.a)}${dots(second,CHART_COLORS.b)}${xlabels}</svg>`;
}
async function loadAnalytics(){const period=$('#analyticsperiod').value;const d=await api('/api/analytics?period='+encodeURIComponent(period));const a=d.data;renderLineChart($('#cashchart'),a.labels,a.income,a.expense,'Pemasukan','Pengeluaran');renderLineChart($('#savingchart'),a.labels,a.saving_deposit,a.saving_withdrawal,'Setoran','Penarikan');renderLineChart($('#debtchart'),a.labels,a.debt,a.debt_payment,'Utang baru','Pembayaran');}
$('#analyticsperiod').onchange=()=>loadAnalytics().catch(e=>toast('Gagal memuat analitik: '+e.message,true));
$('#helpbtn').onclick=()=>$('#helpmodal').classList.remove('hide');$('#closehelp').onclick=()=>$('#helpmodal').classList.add('hide');$('#helpmodal').onclick=e=>{if(e.target.id==='helpmodal')e.currentTarget.classList.add('hide')};

// Tema tersimpan lokal. Ikon dibuat dengan SVG, bukan emoji.
function applyTheme(theme){document.documentElement.dataset.theme=theme;const dark=theme==='dark';$('#themeIcon').innerHTML=dark?'<path d="M20.5 15.2A8.5 8.5 0 0 1 8.8 3.5 8.6 8.6 0 1 0 20.5 15.2Z"/>':'<circle cx="12" cy="12" r="4"/><path d="M12 2v2m0 16v2M4.93 4.93l1.42 1.42m11.3 11.3 1.42 1.42M2 12h2m16 0h2M4.93 19.07l1.42-1.42m11.3-11.3 1.42-1.42"/>';$('#themeToggle').setAttribute('aria-label',dark?'Ganti ke tema terang':'Ganti ke tema gelap');const meta=document.querySelector('meta[name="theme-color"]');if(meta)meta.content=dark?'#101820':'#f5f7fa'}
let savedTheme='light';try{savedTheme=localStorage.getItem('finance-theme')||'light'}catch{}applyTheme(savedTheme);
$('#themeToggle').onclick=()=>{const next=document.documentElement.dataset.theme==='dark'?'light':'dark';applyTheme(next);try{localStorage.setItem('finance-theme',next)}catch{}};
$('#date').textContent=new Date().toLocaleDateString('id-ID',{weekday:'short',day:'2-digit',month:'short',year:'numeric'});loadDashboard().catch(e=>toast('Gagal memuat: '+e.message,true));


async function exportFinanceCSV(){try{const d=await api('/api/transactions?limit=1000');const rows=[['ID','Tanggal','Jenis','Nominal','Keterangan','Kategori'],...d.data.map(r=>[r.id,r.created_at,r.type,r.amount,r.description,r.category])];const csv='\uFEFF'+rows.map(row=>row.map(v=>'"'+String(v??'').replace(/"/g,'""')+'"').join(';')).join('\r\n');const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([csv],{type:'text/csv;charset=utf-8'}));a.download='keuangan-mysuite.csv';a.click();URL.revokeObjectURL(a.href)}catch(e){toast('Gagal mengekspor: '+e.message,true)}}

// XLS kompatibel Excel: SpreadsheetML 2003, tanpa library eksternal.
function xmlEscape(value){
  return String(value ?? '').replace(/&/g,'&amp;').replace(/</g,'&lt;')
    .replace(/>/g,'&gt;').replace(/"/g,'&quot;').replace(/'/g,'&apos;');
}
function xlsCell(value, type){
  const t=type || (typeof value === 'number' ? 'Number' : 'String');
  return `<Cell><Data ss:Type="${t}">${xmlEscape(value)}</Data></Cell>`;
}
async function exportFinanceXLS(){
  try{
    if(!window.FinanceXLSX)throw Error('Modul Excel belum termuat.');
    const [transactions,budgets]=await Promise.all([
      api('/api/transactions?limit=100000'),api('/api/budgets')
    ]);
    const rows=transactions.data||[];
    const txRows=[['ID','Jenis','Arah','Tanggal','Nominal','Keterangan','Kategori'],
      ...rows.map(r=>[Number(r.id),accountOf(r.type),signOf(r.type),String(r.created_at||''),Number(r.amount),r.description,r.category||'Tanpa kategori'])];
    const budgetRows=[['Periode','Anggaran'],...['daily','weekly','monthly'].map(k=>[k,Number(budgets.data?.[k]||0)])];
    const bytes=FinanceXLSX.write({Transaksi:txRows,Budget:budgetRows});
    const blob=new Blob([bytes],{type:'application/vnd.openxmlformats-officedocument.spreadsheetml.sheet'});
    if(window.MySuiteNative&&typeof MySuiteNative.saveFile==='function'){
      const dataUrl=await new Promise((resolve,reject)=>{
        const reader=new FileReader();reader.onload=()=>resolve(String(reader.result||''));reader.onerror=()=>reject(new Error('Gagal membaca file hasil ekspor'));reader.readAsDataURL(blob);
      });
      const encoded=String(dataUrl).split(',')[1]||'';
      const saved=JSON.parse(MySuiteNative.saveFile(encoded,'finance.xlsx','application/vnd.openxmlformats-officedocument.spreadsheetml.sheet','Download'));
      if(!saved.ok)throw new Error(saved.error||'Gagal menyimpan file');
      toast('File finance.xlsx tersimpan di Downloads');
    }else{
      const url=URL.createObjectURL(blob),a=document.createElement('a');
      a.href=url;a.download='finance.xlsx';document.body.appendChild(a);a.click();a.remove();
      setTimeout(()=>URL.revokeObjectURL(url),1500);
      toast('File finance.xlsx berhasil diekspor');
    }
  }catch(e){toast('Gagal mengekspor: '+e.message,true)}
}
function parseFinanceXML(text){
  const doc=new DOMParser().parseFromString(text,'application/xml');
  if(doc.querySelector('parsererror'))throw Error('File bukan Excel XML MySuite. XLS/XLSX biner belum didukung; gunakan finance.xml hasil ekspor MySuite.');
  const ns='urn:schemas-microsoft-com:office:spreadsheet';
  const worksheets=[...doc.getElementsByTagNameNS(ns,'Worksheet')];
  if(!worksheets.length)throw Error('Sheet Transaksi tidak ditemukan di file Excel XML.');
  const getRows=sheet=>[...sheet.getElementsByTagNameNS(ns,'Row')].map(row=>
    [...row.getElementsByTagNameNS(ns,'Cell')].map(cell=>{
      const data=cell.getElementsByTagNameNS(ns,'Data')[0];
      return data ? data.textContent : '';
    })
  );
  const txSheet=worksheets.find(w=>w.getAttributeNS(ns,'Name')==='Transaksi')||worksheets[0];
  const rows=getRows(txSheet);
  if(rows.length<1)throw Error('Sheet transaksi kosong.');
  const headers=rows.shift().map(x=>String(x).trim().toLowerCase());
  const idx=(...names)=>headers.findIndex(h=>names.includes(h));
  const columns={
    id:idx('id'),date:idx('tanggal','created_at'),type:idx('jenis','type'),sign:idx('arah','sign'),
    amount:idx('nominal','amount'),description:idx('keterangan','description'),category:idx('kategori','category')
  };
  if(columns.type<0||columns.amount<0||columns.description<0)
    throw Error('Kolom wajib tidak lengkap (Jenis, Nominal, Keterangan).');
  const allowed=new Set(['income','expense','debt','debt_payment','saving_deposit','saving_withdrawal']);
  const transactions=rows.filter(r=>r.some(v=>String(v).trim()!=='')).map((r,i)=>{
    const amount=Number(String(r[columns.amount]??'').replace(/\s/g,'').replace(/\.(?=\d{3}(?:\D|$))/g,'').replace(',','.'));
    let type=String(r[columns.type]??'').trim().toLowerCase();
    if(['cash','vault','debt'].includes(type)&&columns.sign>=0){const sign=String(r[columns.sign]||'+').trim();type=typeOf(type,sign)}
    const description=String(r[columns.description]??'').trim();
    if(!allowed.has(type)||!Number.isSafeInteger(amount)||amount<=0||amount>1e12||!description)
      throw Error(`Data transaksi baris ${i+2} tidak valid.`);
    return {
      id:columns.id>=0 && Number.isSafeInteger(Number(r[columns.id])) && Number(r[columns.id])>0 ? Number(r[columns.id]) : i+1,
      created_at:String(r[columns.date]||new Date().toISOString().slice(0,19).replace('T',' ')),
      type,amount,description,
      category:String(r[columns.category]||'Tanpa kategori')
    };
  });
  let budgets={daily:0,weekly:0,monthly:0};
  const budgetSheet=worksheets.find(w=>w.getAttributeNS(ns,'Name')==='Budget');
  if(budgetSheet){
    const br=getRows(budgetSheet);br.shift();
    for(const row of br){const key=String(row[0]||'').trim();if(key in budgets)budgets[key]=Math.max(0,Number(row[1])||0)}
  }
  if(!transactions.length)throw Error('Tidak ada transaksi yang dapat diimpor.');
  return {transactions,budgets};
}
async function importFinanceXLS(file){
  if(!file)return;
  try{
    if(file.size>10*1024*1024)throw Error('Ukuran file maksimal 10 MB.');
    const parsed=parseFinanceXLS(await file.text());
    const total=parsed.transactions.length;
    if(!confirm(`Impor ${total} transaksi dari file Excel XML? Data transaksi dan budget saat ini akan diganti dengan isi file.`))return;
    await api('/api/import',{method:'POST',body:JSON.stringify(parsed)});
    await Promise.all([loadTransactions(),loadDashboard(),loadAnalytics(),loadBudgets(),loadLogs()]);
    toast(`${total} transaksi berhasil diimpor`);
  }catch(e){toast('Gagal mengimpor Excel XML: '+e.message,true)}
  finally{$('#financeXlsInput').value=''}
}
function parseFinanceXLSX(sheets){
  const sheetName=Object.keys(sheets).find(n=>n.toLowerCase()==='transaksi')||Object.keys(sheets)[0];
  if(!sheetName)throw Error('Sheet Transaksi tidak ditemukan.');
  const rows=[...(sheets[sheetName]||[])];
  if(rows.length<2)throw Error('Sheet transaksi kosong.');
  const headers=rows.shift().map(x=>String(x??'').trim().toLowerCase());
  const idx=(...names)=>headers.findIndex(h=>names.includes(h));
  const c={id:idx('id'),date:idx('tanggal','created_at'),type:idx('jenis','type'),sign:idx('arah','sign'),amount:idx('nominal','amount'),description:idx('keterangan','description'),category:idx('kategori','category')};
  if(c.type<0||c.amount<0||c.description<0)throw Error('Kolom wajib tidak lengkap (Jenis, Nominal, Keterangan).');
  const allowed=new Set(['income','expense','debt','debt_payment','saving_deposit','saving_withdrawal']);
  const transactions=rows.filter(r=>r.some(v=>String(v??'').trim()!=='')).map((r,i)=>{
    const rawAmount=String(r[c.amount]??'').trim();
    const amount=Number(rawAmount.replace(/\s/g,'').replace(/\.(?=\d{3}(?:\D|$))/g,'').replace(',','.'));
    let type=String(r[c.type]??'').trim().toLowerCase();
    if(['cash','vault','dept','debt'].includes(type)&&c.sign>=0){
      const account=type==='dept'?'debt':type;
      type=typeOf(account,String(r[c.sign]||'+').trim());
    }
    const description=String(r[c.description]??'').trim();
    if(!allowed.has(type)||!Number.isSafeInteger(amount)||amount<=0||amount>1e12||!description)throw Error(`Data transaksi baris ${i+2} tidak valid.`);
    let date=String(r[c.date]??'').trim();
    // Excel stores dates as serial numbers; convert them to local ISO-like text.
    if(date&&/^\d+(\.\d+)?$/.test(date)){
      const d=new Date(Date.UTC(1899,11,30)+Number(date)*86400000);
      if(!Number.isNaN(d.getTime()))date=d.toISOString().slice(0,10)+' 00:00:00';
    }
    return {id:c.id>=0&&Number.isSafeInteger(Number(r[c.id]))&&Number(r[c.id])>0?Number(r[c.id]):i+1,
      created_at:date||new Date().toISOString().slice(0,19).replace('T',' '),type,amount,description,
      category:String(c.category>=0?r[c.category]||'Tanpa kategori':'Tanpa kategori')};
  });
  let budgets={daily:0,weekly:0,monthly:0};
  const bname=Object.keys(sheets).find(n=>n.toLowerCase()==='budget');
  if(bname){const br=[...(sheets[bname]||[])];br.shift();for(const row of br){const key=String(row[0]||'').trim();if(key in budgets){const value=Number(row[1]);if(Number.isFinite(value)&&value>=0)budgets[key]=value;}}}
  if(!transactions.length)throw Error('Tidak ada transaksi yang dapat diimpor.');
  return {transactions,budgets};
}
async function importFinanceXLS(file){
  if(!file)return;
  try{
    if(file.size>20*1024*1024)throw Error('Ukuran file maksimal 20 MB.');
    let parsed;
    const name=String(file.name||'').toLowerCase();
    if(name.endsWith('.xml')){
      parsed=parseFinanceXML(await file.text());
    }else if(name.endsWith('.xlsx')||file.type==='application/vnd.openxmlformats-officedocument.spreadsheetml.sheet'){
      if(!window.FinanceXLSX)throw Error('Modul Excel belum termuat.');
      parsed=parseFinanceXLSX(await FinanceXLSX.read(file));
    }else{
      throw Error('Format tidak didukung. Pilih .xlsx atau Excel XML lama (.xml).');
    }
    const total=parsed.transactions.length;
    if(!confirm(`Impor ${total} transaksi dari file Excel? Data transaksi dan budget saat ini akan diganti dengan isi file.`))return;
    await api('/api/import',{method:'POST',body:JSON.stringify(parsed)});
    await Promise.all([loadTransactions(),loadDashboard(),loadAnalytics(),loadBudgets(),loadLogs()]);
    toast(`${total} transaksi berhasil diimpor`);
  }catch(e){toast('Gagal mengimpor Excel: '+e.message,true)}
  finally{$('#financeXlsInput').value=''}
}
const financeXlsInput=$('#financeXlsInput');
if(financeXlsInput)financeXlsInput.addEventListener('change',e=>importFinanceXLS(e.target.files?.[0]));

// Native Android integration: notification permission is requested only after explicit user action.
const nativeNotifyButton=document.getElementById('nativeNotifyBtn');
if(nativeNotifyButton){nativeNotifyButton.addEventListener('click',()=>{if(window.FinanceNative){FinanceNative.requestNotifications()}else toast('Fitur ini tersedia di aplikasi Android.');});}
window.addEventListener('nativePermissionResult',e=>toast(e.detail.granted?'Izin notifikasi diaktifkan.':'Izin notifikasi tidak diberikan.',!e.detail.granted));
