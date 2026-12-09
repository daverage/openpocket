// SPDX-License-Identifier: GPL-3.0-only
const input=document.querySelector("#effect-search"),cards=[...document.querySelectorAll(".effect")],count=document.querySelector("#effect-count");
function filter(){const q=input.value.trim().toLowerCase().split(/\s+/).filter(Boolean);let n=0;for(const c of cards){c.hidden=!q.every(term=>c.textContent.toLowerCase().includes(term));if(!c.hidden)n++;}count.textContent=n+" of "+cards.length+" effect families";}
input.addEventListener("input",filter);filter();
