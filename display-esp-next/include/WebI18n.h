#pragma once
#include <Arduino.h>

// Sprachumschaltung der Weboberflaeche. Die Seiten bleiben deutsch im Quelltext; der Browser
// holt /i18n.js, das (fuer Englisch/Niederlaendisch) ein Woerterbuch Deutsch -> Sprache und
// einen Uebersetzer enthaelt. Der Uebersetzer ersetzt Texte, Platzhalter und Titel und
// beobachtet die Seite, damit auch spaeter von Skripten gesetzte Meldungen uebersetzt werden.
// Woerterbuch: i18n/web.py -> src/WebI18nData.inc (tools/make_i18n.py).
static const char WEB_I18N_CLIENT[] PROGMEM = R"I18NJS(
(function(){
var D=window.SC_DICT||{},F=window.SC_FRAG||[],L=window.SC_LANG||"de",A=!!window.SC_AWN;
document.documentElement.lang=L;
if(L==="de"&&!A)return;
var done=new WeakMap();
function aw(s){return s.split("Innen 2").join("Vorzelt").split("Inside 2").join("Awning").split("Binnen 2").join("Voortent")}
function keep(n){return !!(n&&n.closest&&n.closest("[data-keep]"))}
function tx(s){
  if(!s||L==="de")return s;
  var m=/^(\s*)([\s\S]*?)(\s*)$/.exec(s),c=m[2];
  if(!c)return s;
  var r=D[c];
  if(r===undefined){
    r=c;
    for(var i=0;i<F.length;i++){if(r.indexOf(F[i][0])>=0)r=r.split(F[i][0]).join(F[i][1])}
  }
  return m[1]+r+m[3];
}
function node(n){
  if(n.nodeType===3){
    var p=n.parentNode;
    if(p&&(p.nodeName==="SCRIPT"||p.nodeName==="STYLE"))return;
    if(done.get(n)===n.data)return;
    var t=tx(n.data);
    if(A&&!keep(p))t=aw(t);
    if(t!==n.data)n.data=t;
    done.set(n,n.data);
  }else if(n.nodeType===1){
    if(n.nodeName==="SCRIPT"||n.nodeName==="STYLE")return;
    var a=["placeholder","title","aria-label"];
    for(var i=0;i<a.length;i++){
      var v=n.getAttribute(a[i]);
      if(v){var t2=tx(v);if(A&&!keep(n))t2=aw(t2);if(t2!==v)n.setAttribute(a[i],t2)}
    }
    for(var c=n.firstChild;c;c=c.nextSibling)node(c);
  }
}
function start(){
  document.title=tx(document.title);
  node(document.body);
  new MutationObserver(function(ms){
    for(var i=0;i<ms.length;i++){
      var m=ms[i];
      if(m.type==="characterData")node(m.target);
      else if(m.type==="attributes")node(m.target);
      else for(var j=0;j<m.addedNodes.length;j++)node(m.addedNodes[j]);
    }
  }).observe(document.body,{childList:true,characterData:true,subtree:true,attributes:true,attributeFilter:["placeholder","title","aria-label"]});
}
var oa=window.alert,oc=window.confirm;
window.alert=function(m){return oa.call(window,tx(String(m)))};
window.confirm=function(m){return oc.call(window,tx(String(m)))};
if(document.readyState==="loading")document.addEventListener("DOMContentLoaded",start);else start();
window.scT=tx;
})();
)I18NJS";
