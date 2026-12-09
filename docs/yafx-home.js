// SPDX-License-Identifier: GPL-3.0-only
const status=document.querySelector("#release-status");
try {
  const response=await fetch("firmware/manifest.json",{cache:"no-store"});
  if(!response.ok)throw Error("HTTP "+response.status);
  const m=await response.json();
  if(!Number.isInteger(m.version)||!Array.isArray(m.packages)||!m.packages.length)throw Error("Invalid manifest");
  const builds=[...new Set(m.packages.map(p=>String(p.product||"").match(/_(\d+)$/)?.[1]).filter(Boolean))];
  status.textContent="Available firmware: v"+m.version+(builds.length===1?" · build "+builds[0]:"")+" · ";
  const a=document.createElement("a");a.href="https://github.com/daverage/openpocket/releases/latest";a.textContent="Release downloads";status.append(a);
}catch{status.textContent="Firmware manifest not available on this copy of the site. ";const a=document.createElement("a");a.href="https://github.com/daverage/openpocket/releases/latest";a.textContent="Check GitHub releases";status.append(a);}
