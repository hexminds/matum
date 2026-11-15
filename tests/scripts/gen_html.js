const fs = require('fs');
const path = require('path');

const reportDir = path.join(__dirname, '..', 'test_reports');
const jsonPath = path.join(reportDir, 'results.json');
const htmlPath = path.join(reportDir, 'report.html');

const data = JSON.parse(fs.readFileSync(jsonPath, 'utf8').replace(/^\uFEFF/, ''));

const escape = s => String(s).replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/\r/g, '');

const typeTagMap = {
    run: '<span class="tag tag-run">运行验证</span>',
    run_input: '<span class="tag tag-input">输入验证</span>',
    compile_error: '<span class="tag tag-error">编译错误检测</span>'
};
const typeTag = t => typeTagMap[t] || '<span class="tag tag-run">运行验证</span>';

const PAGE_SIZE = 20;
const pct = (data.passed / data.total * 100).toFixed(1);

const catMap = new Map();
data.results.forEach(r => {
    const cat = r.Category || r.Name.split('/')[0];
    if (!catMap.has(cat)) catMap.set(cat, []);
    catMap.get(cat).push(r);
});

let categories = data.categories || [];
if (categories.length > 0) {
    categories.sort((a, b) => a.order - b.order);
} else {
    for (const cat of catMap.keys()) {
        categories.push({ id: cat, name: cat, name_en: cat, description: '', description_en: '', order: 99 });
    }
}

function formatDuration(ms) {
    if (!ms && ms !== 0) return '';
    if (ms < 1) return '<1ms';
    if (ms < 1000) return ms + 'ms';
    return (ms / 1000).toFixed(2) + 's';
}

function sourceBlock(code) {
    if (!code) return '';
    return '<pre class="source-code">' + escape(code).replace(/\n/g, '<br>') + '</pre>';
}

// 中间表示区块：每个阶段独立折叠展示（token 序列 / AST / 三地址码）
function dumpSection(title, text, emptyNote) {
    if (!text) {
        return '<div class="dump-section"><details><summary>' + title +
            '</summary><pre class="dump-text dim">（无：' + escape(emptyNote) + '）</pre></details></div>';
    }
    return '<div class="dump-section"><details><summary>' + title +
        ' <span class="dump-meta">' + text.split('\n').length + ' 行 / ' + text.length +
        ' 字符</span></summary><pre class="dump-text">' + escape(text) + '</pre></details></div>';
}

const projectRoot = path.resolve(__dirname, '..', '..');

function cmdButtonBar(cmdId, label) {
    return '<div class="cmd-bar">' +
        '<span class="cmd-label">' + label + '</span>' +
        '<span class="cmd-actions">' +
        '<button class="btn-copy" onclick="event.stopPropagation();copyCmd(\'' + cmdId + '\')" title="复制命令">📋</button>' +
        '<button class="btn-term" onclick="event.stopPropagation();openExplorer()" title="在资源管理器中打开项目目录">📁</button>' +
        '</span></div>';
}

function detailPage(r, idx) {
    const ccId = 'cc-' + idx;
    const rcId = 'rc-' + idx;
    const statusIcon = r.Status === 'PASS' ? '✅ 通过' : '❌ 失败';
    const statusCls = r.Status === 'PASS' ? 'detail-pass' : 'detail-fail';
    let html = '<div class="detail-page" id="dp-' + idx + '">';

    html += '<div class="detail-title-row">';
    html += '<span class="detail-test-name">' + escape(r.Name) + '</span>';
    html += '<span class="detail-status ' + statusCls + '">' + statusIcon + '</span>';
    html += typeTag(r.Type);
    html += '<span class="dur">⏱ ' + formatDuration(r.Duration) + '</span>';
    html += '</div>';

    html += '<div class="detail-grid">';
    html += '<div class="detail-section"><h4>📄 源代码</h4>';
    html += sourceBlock(r.Source);
    html += '</div>';
    html += '<div class="detail-col">';
    html += '<div class="detail-section">';
    html += cmdButtonBar(ccId, '⚙️ 编译命令');
    html += '<pre class="cmd" id="' + ccId + '">' + escape(r.CompileCommand || '') + '</pre></div>';
    if (r.RunCommand) {
        html += '<div class="detail-section">';
        html += cmdButtonBar(rcId, '▶️ 运行命令');
        html += '<pre class="cmd" id="' + rcId + '">' + escape(r.RunCommand) + '</pre></div>';
    }
    if (r.Type === 'run_input' && r.Input) {
        html += '<div class="detail-section"><h4>⌨️ 标准输入</h4>';
        html += '<pre class="io-text">' + escape(r.Input) + '</pre></div>';
    }
    html += '</div>';
    html += '<div class="detail-col">';
    html += '<div class="detail-section"><h4>📤 期望输出</h4>';
    html += '<pre class="io-text">' + escape(r.Expected).replace(/\\n/g, '\n') + '</pre></div>';
    html += '<div class="detail-section"><h4>📥 实际输出</h4>';
    html += '<pre class="io-text">' + escape(r.Actual) + '</pre></div>';
    if (r.CompileOutput && r.Type === 'run' && r.Status === 'PASS') {
        html += '<div class="detail-section"><h4>🔧 编译输出</h4>';
        html += '<pre class="io-text dim">' + escape(r.CompileOutput) + '</pre></div>';
    }
    html += '</div></div>';

    // 中间表示：分别展示 token 序列、AST、三地址码
    let emptyNote = '该用例未采集中间表示';
    if (r.CompileCommand && r.CompileCommand.indexOf('stage1.exe') >= 0) {
        emptyNote = '该用例由 stage1 自托管编译器驱动，未经过 matumc 的中间表示输出';
    } else if (r.Type === 'compile_error') {
        emptyNote = '编译在语法/语义检查阶段中止，未生成该阶段输出';
    }
    html += '<div class="dump-area"><h3>🔬 中间表示</h3>';
    html += '<div class="dump-grid">';
    html += dumpSection('🔤 Token 序列', r.Tokens, emptyNote);
    html += dumpSection('🌳 AST', r.Ast, emptyNote);
    html += dumpSection('🧩 三地址码（TAC）', r.Ir, emptyNote);
    html += '</div></div>';

    html += '</div>';
    return html;
}

function buildTable(results, startIdx) {
    let rows = '';
    results.forEach((r, i) => {
        const idx = startIdx + i;
        const dur = formatDuration(r.Duration);
        const statusCls = r.Status === 'PASS' ? 'tr-pass' : 'tr-fail';
        rows += '<tr class="test-row ' + statusCls + '" data-status="' + r.Status + '" onclick="navigateToTest(' + idx + ')">' +
            '<td class="expand-icon">→</td>' +
            '<td class="col-num">' + (i + 1) + '</td>' +
            '<td>' + escape(r.Name) + '</td>' +
            '<td>' + typeTag(r.Type) + '</td>' +
            '<td class="expect">' + escape(r.Expected).replace(/\\n/g, '<br>') + '</td>' +
            '<td class="actual">' + escape(r.Actual).replace(/\n/g, '<br>') + '</td>' +
            '<td><span class="dur">' + dur + '</span> ' + (r.Status === 'PASS' ? '✅' : '❌') + '</td>' +
        '</tr>\n';
    });
    return rows;
}

function tabId(cat) { return 'tab-' + cat.replace(/[^a-z0-9-]/g, '-'); }

let tabButtons = '';
let tabContents = '';

tabButtons += '<button class="tab-btn active" onclick="showTab(\'tab-all\', this)">全部</button>\n';
tabContents += '<div class="tab-panel active" id="tab-all" data-panel="tab-all">\n' +
    '<div class="cat-desc">所有测试分类的汇总视图 · 点击行跳转详情</div>\n' +
    '<table><thead><tr><th class="col-expand"></th><th class="col-num">#</th><th>测试名称</th><th>类型</th><th>期望结果</th><th>实际结果</th><th>状态</th></tr></thead>\n<tbody id="tbody-tab-all">\n';
tabContents += buildTable(data.results, 0);
tabContents += '</tbody></table>\n<div class="pager" id="pager-tab-all"></div></div>\n';

categories.forEach(cat => {
    const id = cat.id;
    const tid = tabId(id);
    const results = catMap.get(id) || [];
    const passCount = results.filter(r => r.Status === 'PASS').length;
    const failCount = results.length - passCount;
    const cls = failCount > 0 ? 'has-fail' : '';
    const loc = cat['zh-Hans-CN'] || cat;
    const label = (loc.name && loc.name !== id) ? loc.name : id;

    const startIdx = data.results.findIndex(r => (r.Category || r.Name.split('/')[0]) === id);

    tabButtons += '<button class="tab-btn ' + cls + '" onclick="showTab(\'' + tid + '\', this)">' + label + ' <span>(' + passCount + '/' + results.length + ')</span></button>\n';

    const desc = loc.description || '';
    tabContents += '<div class="tab-panel" id="' + tid + '" data-panel="' + tid + '">\n';
    if (desc) tabContents += '<div class="cat-desc">' + escape(desc) + ' · 点击行跳转详情</div>\n';
    tabContents += '<table><thead><tr><th class="col-expand"></th><th class="col-num">#</th><th>测试名称</th><th>类型</th><th>期望结果</th><th>实际结果</th><th>状态</th></tr></thead>\n<tbody id="tbody-' + tid + '">\n';
    tabContents += buildTable(results, startIdx >= 0 ? startIdx : 0);
    tabContents += '</tbody></table>\n<div class="pager" id="pager-' + tid + '"></div></div>\n';
});

let detailPages = '';
data.results.forEach((r, i) => {
    detailPages += detailPage(r, i);
});

const script = [
'var PAGE_SIZE=' + PAGE_SIZE + ';',
'var PROJECT_ROOT=' + JSON.stringify(projectRoot) + ';',
'var panelState={};',
'document.querySelectorAll(".tab-panel").forEach(function(p){',
'  panelState[p.id]={page:1,filter:"all"};',
'});',

'function showTab(id,btn){',
'  document.querySelectorAll(".tab-panel").forEach(function(p){p.classList.remove("active");});',
'  document.querySelectorAll(".tab-btn").forEach(function(b){b.classList.remove("active");});',
'  document.getElementById(id).classList.add("active");',
'  btn.classList.add("active");',
'  if(!panelState[id])panelState[id]={page:1,filter:"all"};',
'  document.querySelectorAll(".summary .card").forEach(function(c){c.classList.remove("sel");});',
'  var f=panelState[id].filter;',
'  var sc=document.getElementById("sc-"+f);',
'  if(sc)sc.classList.add("sel");',
'  renderPage(id);',
'}',

'function applyFilter(filter){',
'  var active=document.querySelector(".tab-panel.active");',
'  if(!active)return;',
'  var id=active.id;',
'  panelState[id].filter=filter;',
'  panelState[id].page=1;',
'  document.querySelectorAll(".summary .card").forEach(function(c){c.classList.remove("sel");});',
'  var sc=document.getElementById("sc-"+filter);',
'  if(sc)sc.classList.add("sel");',
'  renderPage(id);',
'}',

'function goToPage(panelId,page){',
'  panelState[panelId].page=page;',
'  renderPage(panelId);',
'}',

'function renderPage(panelId){',
'  var st=panelState[panelId];',
'  if(!st)return;',
'  var filter=st.filter;',
'  var page=st.page;',
'  var tbody=document.getElementById("tbody-"+panelId);',
'  var pager=document.getElementById("pager-"+panelId);',
'  if(!tbody||!pager)return;',
'  var rows=tbody.querySelectorAll("tr.test-row");',
'  var visibleRows=[];',
'  rows.forEach(function(r){',
'    if(filter==="all"||r.getAttribute("data-status")===filter.toUpperCase()){',
'      visibleRows.push(r);',
'    }',
'  });',
'  var total=visibleRows.length;',
'  var totalPages=Math.ceil(total/PAGE_SIZE)||1;',
'  if(page>totalPages){page=totalPages;st.page=page;}',
'  var start=(page-1)*PAGE_SIZE;',
'  var end=Math.min(start+PAGE_SIZE,total);',
'  rows.forEach(function(r){',
'    var inFilter=(filter==="all"||r.getAttribute("data-status")===filter.toUpperCase());',
'    var idx=visibleRows.indexOf(r);',
'    var onPage=inFilter&&idx>=start&&idx<end;',
'    r.style.display=onPage?"":"none";',
'  });',
'  var html="";',
'  if(totalPages>1){',
'    html+=\'<span class="pg-info">\'+start+\'-\'+end+\' / \'+total+\'</span>\';',
'    html+=\'<button class="pg-btn\'+(page<=1?" disabled":"")+\'" onclick="goToPage(\\\'\'+panelId+\'\\\',\'+(page-1)+\')">◀ 上一页</button>\';',
'    var maxShow=7;',
'    var pStart=Math.max(1,page-Math.floor(maxShow/2));',
'    var pEnd=Math.min(totalPages,pStart+maxShow-1);',
'    if(pEnd-pStart<maxShow-1)pStart=Math.max(1,pEnd-maxShow+1);',
'    for(var i=pStart;i<=pEnd;i++){',
'      html+=\'<button class="pg-btn pg-num\'+(i===page?" active":"")+\'" onclick="goToPage(\\\'\'+panelId+\'\\\',\'+i+\')">\'+i+\'</button>\';',
'    }',
'    html+=\'<button class="pg-btn\'+(page>=totalPages?" disabled":"")+\'" onclick="goToPage(\\\'\'+panelId+\'\\\',\'+(page+1)+\')">下一页 ▶</button>\';',
'  }',
'  pager.innerHTML=html;',
'}',

'function navigateToTest(idx){',
'  window.location.hash="test-"+idx;',
'}',

'function goBack(){',
'  window.location.hash="";',
'}',

'function showDetail(idx){',
'  var dp=document.getElementById("dp-"+idx);',
'  if(!dp)return;',
'  var content=document.getElementById("detail-content");',
'  content.innerHTML="";',
'  content.appendChild(dp.cloneNode(true));',
'  document.getElementById("main-view").style.display="none";',
'  document.getElementById("detail-view").style.display="block";',
'  window.scrollTo(0,0);',
'}',

'function showMain(){',
'  document.getElementById("detail-view").style.display="none";',
'  document.getElementById("main-view").style.display="block";',
'}',

'function hashChanged(){',
'  var hash=window.location.hash;',
'  if(hash.lastIndexOf("#test-",0)===0){',
'    var idx=parseInt(hash.replace("#test-",""));',
'    if(!isNaN(idx))showDetail(idx);',
'  }else{',
'    showMain();',
'  }',
'}',

'window.addEventListener("hashchange",hashChanged);',

'function copyCmd(id){',
'  var el=document.getElementById(id);',
'  if(!el)return;',
'  var text=el.textContent.trim();',
'  if(navigator.clipboard&&navigator.clipboard.writeText){',
'    navigator.clipboard.writeText(text).then(function(){',
'      var btn=el.previousElementSibling.querySelector(".btn-copy");',
'      if(btn){btn.textContent="✅";setTimeout(function(){btn.textContent="📋";},1500);}',
'    });',
'  }else{',
'    var ta=document.createElement("textarea");',
'    ta.value=text;ta.style.position="fixed";ta.style.opacity="0";',
'    document.body.appendChild(ta);ta.select();',
'    document.execCommand("copy");document.body.removeChild(ta);',
'    var btn2=el.previousElementSibling.querySelector(".btn-copy");',
'    if(btn2){btn2.textContent="✅";setTimeout(function(){btn2.textContent="📋";},1500);}',
'  }',
'}',

'function openExplorer(){',
'  var bat="@echo off\\r\\nexplorer \\""+PROJECT_ROOT+"\\"";',
'  var blob=new Blob([bat],{type:"application/bat"});',
'  var url=URL.createObjectURL(blob);',
'  var a=document.createElement("a");',
'  a.href=url;a.download="open_project.bat";',
'  document.body.appendChild(a);a.click();',
'  document.body.removeChild(a);',
'  setTimeout(function(){URL.revokeObjectURL(url);},5000);',
'}',

'document.addEventListener("DOMContentLoaded",function(){',
'  document.querySelectorAll(".tab-panel").forEach(function(p){',
'    renderPage(p.id);',
'  });',
'  document.getElementById("sc-all").classList.add("sel");',
'  hashChanged();',
'});'
].join('\n');

const html = '<!DOCTYPE html>\n<html lang="zh-CN">\n<head>\n<meta charset="UTF-8">\n<meta name="viewport" content="width=device-width,initial-scale=1">\n<title>Matum 测试报告</title>\n' +
'<style>\n' +
'*{margin:0;padding:0;box-sizing:border-box}\n' +
'body{font-family:"Segoe UI",system-ui,sans-serif;background:#1e1e1e;color:#d4d4d4;padding:24px;font-size:16px}\n' +
'h1{color:#569cd6;border-bottom:2px solid #333;padding-bottom:12px;margin-bottom:8px;font-size:28px}\n' +
'.subtitle{color:#808080;font-size:15px;margin-bottom:20px}\n' +
'.summary{display:flex;gap:20px;margin:16px 0 24px;flex-wrap:wrap}\n' +
'.summary .card{display:block;text-decoration:none;background:#252526;border-radius:8px;padding:18px 26px;text-align:center;min-width:140px;cursor:pointer;transition:.15s;border:2px solid transparent}\n' +
'.summary .card:hover{border-color:#555;background:#2a2d2e}\n' +
'.summary .card.sel{border-color:#4ec9b0;background:#1a2a2a}\n' +
'.summary .card .num{font-size:36px;font-weight:bold}\n' +
'.summary .card .label{font-size:14px;color:#808080;margin-top:4px}\n' +
'.summary .pass .num{color:#4ec9b0}\n' +
'.summary .fail .num{color:#f14c4c}\n' +
'.summary .total .num{color:#569cd6}\n' +
'.summary .pct .num{color:#dcdcaa}\n' +
'.summary .pct{cursor:default}\n' +
'.summary .pct:hover{border-color:transparent;background:#252526}\n' +
'.tabs{display:flex;gap:4px;flex-wrap:wrap;border-bottom:2px solid #333;padding-bottom:0;margin-bottom:0}\n' +
'.tab-btn{background:none;border:none;color:#808080;padding:9px 18px;font-size:15px;cursor:pointer;border-radius:6px 6px 0 0;transition:.15s;font-weight:500}\n' +
'.tab-btn:hover{color:#d4d4d4;background:#2a2d2e}\n' +
'.tab-btn.active{color:#4ec9b0;background:#252526;border-bottom:2px solid #4ec9b0;border-radius:6px 6px 0 0}\n' +
'.tab-btn span{font-size:13px;color:#666}\n' +
'.tab-btn.active span{color:#4ec9b0}\n' +
'.tab-btn.has-fail span{color:#f14c4c}\n' +
'.tab-panel{display:none;padding-top:16px}\n' +
'.tab-panel.active{display:block}\n' +
'.cat-desc{color:#808080;font-size:14px;margin-bottom:12px;padding:8px 12px;background:#252526;border-radius:6px;border-left:3px solid #4ec9b0}\n' +
'table{width:100%;border-collapse:collapse;margin:12px 0}\n' +
'th{background:#333;color:#dcdcaa;padding:10px 12px;text-align:left;font-size:15px;position:sticky;top:0}\n' +
'td{padding:8px 12px;border-bottom:1px solid #333;font-size:15px;vertical-align:top}\n' +
'.col-expand{width:28px;text-align:center}\n' +
'.col-num{width:44px;text-align:right;color:#666;font-size:14px;padding-right:8px}\n' +
'tr.test-row{cursor:pointer;transition:background .1s}\n' +
'tr.test-row:hover{background:#2a2d2e}\n' +
'tr.test-row .expand-icon{color:#555;font-size:14px;display:inline-block}\n' +
'tr.test-row:hover .expand-icon{color:#4ec9b0}\n' +
'.dur{color:#666;font-size:13px;margin-right:4px}\n' +
'.status-pass{color:#4ec9b0;font-weight:bold}\n' +
'.status-fail{color:#f14c4c;font-weight:bold}\n' +
'.expect,.actual{font-family:"Cascadia Code","Fira Code",Consolas,monospace;font-size:13px;white-space:pre-wrap;word-break:break-all;max-width:380px}\n' +
'.tag{display:inline-block;padding:2px 8px;border-radius:12px;font-size:12px;font-weight:bold}\n' +
'.tag-run{background:#1a3a1a;color:#4ec9b0}\n' +
'.tag-input{background:#1a2a3a;color:#569cd6}\n' +
'.tag-error{background:#3a1a1a;color:#f14c4c}\n' +
'.pager{display:flex;align-items:center;gap:6px;justify-content:center;padding:12px 0;flex-wrap:wrap}\n' +
'.pg-info{color:#808080;font-size:14px;margin-right:8px}\n' +
'.pg-btn{background:#252526;border:1px solid #444;color:#d4d4d4;padding:6px 14px;font-size:14px;border-radius:4px;cursor:pointer;transition:.1s}\n' +
'.pg-btn:hover:not(.disabled){background:#2a2d2e;border-color:#4ec9b0;color:#4ec9b0}\n' +
'.pg-btn.active{background:#4ec9b0;border-color:#4ec9b0;color:#1e1e1e;font-weight:bold}\n' +
'.pg-btn.disabled{opacity:.35;cursor:default}\n' +
'.pg-num{min-width:34px;text-align:center}\n' +

'.back-btn{background:#252526;border:1px solid #444;color:#d4d4d4;padding:8px 18px;font-size:15px;border-radius:6px;cursor:pointer;transition:.12s;margin-bottom:16px;display:inline-flex;align-items:center;gap:6px}\n' +
'.back-btn:hover{background:#2a2d2e;border-color:#4ec9b0;color:#4ec9b0}\n' +

'.detail-title-row{display:flex;align-items:center;gap:12px;margin-bottom:16px;padding-bottom:12px;border-bottom:1px solid #333;flex-wrap:wrap}\n' +
'.detail-test-name{font-size:22px;font-weight:bold;color:#d4d4d4}\n' +
'.detail-status{font-size:16px;font-weight:bold}\n' +
'.detail-pass{color:#4ec9b0}\n' +
'.detail-fail{color:#f14c4c}\n' +

'.detail-grid{display:flex;gap:20px;flex-wrap:wrap}\n' +
'.detail-section{flex:1;min-width:300px}\n' +
'.detail-col{flex:1;min-width:280px;display:flex;flex-direction:column;gap:10px}\n' +
'.detail-section h4{color:#569cd6;font-size:15px;margin-bottom:6px;font-weight:600}\n' +
'pre{font-family:"Cascadia Code","Fira Code",Consolas,monospace;font-size:13px;border-radius:6px;margin:0;overflow-x:auto}\n' +
'.source-code{background:#1a1a1a;color:#d4d4d4;padding:12px;line-height:1.5;max-height:500px;overflow-y:auto;white-space:pre;border:1px solid #333}\n' +
'.cmd-bar{display:flex;align-items:center;justify-content:space-between;margin-bottom:4px}\n' +
'.cmd-label{font-size:15px;color:#569cd6;font-weight:600}\n' +
'.cmd-actions{display:flex;gap:4px}\n' +
'.btn-copy,.btn-term{background:#252526;border:1px solid #444;color:#888;font-size:16px;width:30px;height:26px;border-radius:4px;cursor:pointer;display:inline-flex;align-items:center;justify-content:center;transition:.12s;line-height:1;padding:0}\n' +
'.btn-copy:hover,.btn-term:hover{background:#2a2d2e;border-color:#4ec9b0;color:#4ec9b0}\n' +
'.btn-copy:active,.btn-term:active{background:#1a3a3a}\n' +
'.cmd{background:#1a221a;color:#4ec9b0;padding:8px 12px;line-height:1.4;white-space:pre-wrap}\n' +
'.io-text{background:#1a1a1a;color:#dcdcaa;padding:8px 12px;line-height:1.4;max-height:300px;overflow-y:auto;white-space:pre-wrap;border:1px solid #333}\n' +
'.io-text.dim{color:#808080}\n' +
'.dump-area{margin-top:24px;border-top:1px solid #333;padding-top:16px}\n' +
'.dump-area h3{color:#569cd6;font-size:16px;margin-bottom:10px;font-weight:600}\n' +
'.dump-grid{display:flex;flex-direction:column;gap:10px}\n' +
'.dump-section summary{cursor:pointer;color:#dcdcaa;font-size:15px;font-weight:600;padding:8px 12px;background:#252526;border-radius:6px;border:1px solid #333;user-select:none}\n' +
'.dump-section summary:hover{border-color:#4ec9b0;color:#4ec9b0}\n' +
'.dump-section summary::-webkit-details-marker{color:#4ec9b0}\n' +
'.dump-meta{color:#666;font-size:12px;font-weight:normal;margin-left:8px}\n' +
'.dump-text{background:#1a1a1a;color:#d4d4d4;padding:12px;line-height:1.45;white-space:pre;max-height:520px;overflow:auto;border:1px solid #333;border-top:none;border-radius:0 0 6px 6px;margin-top:-1px}\n' +
'.dump-text.dim{color:#808080;white-space:pre-wrap}\n' +
'footer{text-align:center;color:#555;margin-top:32px;font-size:14px;border-top:1px solid #333;padding-top:16px}\n' +
'</style>\n' +
'</head>\n<body>\n' +
'<div id="main-view">\n' +
'<h1>🧪 Matum 编译器测试报告</h1>\n' +
'<div class="subtitle">版本 v0.1.0 | 生成时间: ' + data.date + '</div>\n' +
'<div class="summary">\n' +
'  <a href="javascript:void(0)" class="card total sel" id="sc-all" onclick="applyFilter(\'all\')"><div class="num">' + data.total + '</div><div class="label">总计</div></a>\n' +
'  <a href="javascript:void(0)" class="card pass" id="sc-pass" onclick="applyFilter(\'pass\')"><div class="num">' + data.passed + '</div><div class="label">通过</div></a>\n' +
'  <a href="javascript:void(0)" class="card fail" id="sc-fail" onclick="applyFilter(\'fail\')"><div class="num">' + data.failed + '</div><div class="label">失败</div></a>\n' +
'  <span class="card pct"><div class="num">' + pct + '%</div><div class="label">通过率</div></span>\n' +
'</div>\n' +
'<div class="tabs">\n' + tabButtons + '</div>\n' +
tabContents +
'<footer>Matum Compiler Test Report · Generated at ' + data.date + '</footer>\n' +
'</div>\n' +
'<div id="detail-view" style="display:none">\n' +
'<button class="back-btn" onclick="goBack()">← 返回测试列表</button>\n' +
'<div id="detail-content"></div>\n' +
'</div>\n' +
'<div id="detail-pages" style="display:none">\n' + detailPages + '</div>\n' +
'<script>\n' + script + '\n</script>\n' +
'</body>\n</html>';

fs.writeFileSync(htmlPath, html, 'utf8');
console.log('HTML report written: tests/test_reports/report.html');
console.log('Passed:', data.passed, '/', data.total, '(', pct, '%)');
