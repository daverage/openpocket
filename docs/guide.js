// SPDX-License-Identifier: GPL-3.0-only
// The canonical Markdown is fetched from this same site, including offline localhost.
// Showdown is vendored; no external script or service is required.
const repo="https://github.com/daverage/openpocket";
const allowedDocs=new Set(["SOUNDS-AND-CONTROLS","PEDALS","DIFFERENCES-FROM-UPSTREAM","BUILDING","RESCUE","CHANGELOG","MIDI","USB-AUDIO","SIMULATOR","HARDWARE-HANDBOOK","EDITOR-PROTOCOL","AUDIO-SDK","STOCK-FIRMWARE","NAM"]);
const current=new URLSearchParams(location.search).get("doc")||"SOUNDS-AND-CONTROLS";
const content=document.querySelector("#doc-content"),source=document.querySelector("#source-link"),toc=document.querySelector("#toc"),list=document.querySelector("#toc-list");
const base=new URL(".",location.href);
const permitted=new Set("H1 H2 H3 H4 H5 H6 P A IMG UL OL LI TABLE THEAD TBODY TFOOT TR TH TD PRE CODE BLOCKQUOTE HR BR STRONG EM B I DEL S KBD SUP SUB DIV SPAN DL DT DD DETAILS SUMMARY".split(" "));
const drop=new Set("SCRIPT STYLE IFRAME OBJECT EMBED FORM INPUT BUTTON SVG MATH LINK META BASE".split(" "));
function safeUrl(raw,image=false){
  if(!raw)return null;
  if(raw.startsWith("#"))return image?null:raw;
  let u;try{u=new URL(raw,base);}catch{return null;}
  if(!["http:","https:"].includes(u.protocol)||u.username||u.password)return null;
  if(u.origin===base.origin&&u.pathname.startsWith(base.pathname)){
    const path=decodeURIComponent(u.pathname.slice(base.pathname.length));
    const md=path.match(/^([A-Z0-9-]+)\.md$/i);
    if(md&&allowedDocs.has(md[1]))return "guide.html?doc="+md[1]+u.hash;
    if(/^(?:research\/|(?:[A-Z0-9_-]+)\.md$)/i.test(path)&&!allowedDocs.has(path.replace(/\.md$/i,""))){
      const old=path.match(/^WHATS-NEW-v(\d+)\.md$/i);
      if(old)return "guide.html?doc=CHANGELOG"+(Number(old[1])===106?"#openpocket-v106":u.hash);
      return repo+"/tree/archive/pre-gold/docs/"+path+u.hash;
    }
    return u.href;
  }
  if(u.origin===base.origin&&u.pathname.startsWith(new URL("..",base).pathname)){
    const rawPath=raw.replace(/^\.\.\//,"");
    if(raw.startsWith("../"))return repo+"/blob/main/"+rawPath;
  }
  return u.href;
}
function sanitize(doc){
  for(const el of [...doc.body.querySelectorAll("*")]){
    if(drop.has(el.tagName)){el.remove();continue;}
    if(!permitted.has(el.tagName)){el.replaceWith(...el.childNodes);continue;}
    for(const a of [...el.attributes]){
      const name=a.name.toLowerCase();
      if(name==="href"&&el.tagName==="A"){let href=safeUrl(a.value);if(href)el.setAttribute("href",href);else el.removeAttribute(name);}
      else if(name==="src"&&el.tagName==="IMG"){let src=safeUrl(a.value,true);if(src)el.setAttribute("src",src);else el.removeAttribute(name);}
      else if(!["id","title","alt","colspan","rowspan","start"].includes(name)&&!(name==="class"&&el.tagName==="CODE"))el.removeAttribute(name);
    }
  }
  for(const table of doc.body.querySelectorAll("table")){const wrapper=doc.createElement("div");wrapper.className="table-wrap";table.replaceWith(wrapper);wrapper.append(table);}
}
function scrollHash(){if(!location.hash)return;try{document.getElementById(decodeURIComponent(location.hash.slice(1)))?.scrollIntoView();}catch{}}
async function load(){
  if(!allowedDocs.has(current)){content.textContent="Unknown guide. Choose a document from the navigation.";return;}
  source.href=repo+"/blob/main/docs/"+current+".md";
  document.querySelector('[data-doc="'+current+'"]')?.setAttribute("aria-current","page");
  try{
    const res=await fetch(current+".md");if(!res.ok)throw Error("HTTP "+res.status);
    if(!window.showdown)throw Error("Renderer unavailable");
    const converter=new window.showdown.Converter({tables:true,ghCompatibleHeaderId:true,ghCodeBlocks:true,strikethrough:true,tasklists:false,simplifiedAutoLink:true,openLinksInNewWindow:false});
    const html=converter.makeHtml(await res.text()),parsed=new DOMParser().parseFromString(html,"text/html");
    sanitize(parsed);
    content.replaceChildren(...parsed.body.childNodes);
    const headings=[...content.querySelectorAll("h2,h3")];const ids=new Map();
    for(const h of content.querySelectorAll("h1,h2,h3,h4,h5,h6")){
      const id=h.id||h.textContent.toLowerCase().replace(/[^\w\s-]/g,"").replace(/\s/g,"-");
      const n=ids.get(id)||0;ids.set(id,n+1);h.id=n?id+"-"+n:id;
    }
    for(const h of headings){const li=document.createElement("li"),a=document.createElement("a");a.href="#"+encodeURIComponent(h.id);a.textContent=h.textContent;li.append(a);list.append(li);}
    toc.hidden=!headings.length;document.title=(content.querySelector("h1")?.textContent||"Documentation")+" | YAFX";
    requestAnimationFrame(scrollHash);
  }catch(e){content.textContent="Unable to display this guide. Use the GitHub source link above. "+e.message;}
}
window.addEventListener("hashchange",scrollHash);load();
