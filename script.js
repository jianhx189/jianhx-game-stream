(() => {
  'use strict';
  const root = document.documentElement;
  const $ = (sel, src = document) => src.querySelector(sel);
  const $$ = (sel, src = document) => Array.from(src.querySelectorAll(sel));
  const english = root.lang.startsWith('en');
  const tr = (zh,en) => english ? en : zh;
  const hero = $('.hero');
  const media = matchMedia('(prefers-reduced-motion: reduce)');
  const motion = $('.motion');
  let still;
  const saved = () => { try {return localStorage.getItem('ms-motion')} catch {return null} };
  const animations = new Set();
  function animate(node, frames, options) {
    if (still || !node?.animate) return;
    const a = node.animate(frames, options);
    animations.add(a);
    a.onfinish = a.oncancel = () => animations.delete(a);
  }
  function setStill(stop) {
    still = stop;
    root.classList.toggle('still',stop);
    root.classList.toggle('motion-opt-in',!stop && media.matches);
    motion?.setAttribute('aria-pressed',String(stop));
    const label=stop ? tr('播放页面动效','Play animations') : tr('暂停页面动效','Pause animations');
    motion?.setAttribute('aria-label',label);
    if (motion) motion.title=label;
    if (stop) {
      animations.forEach(a => a.cancel());
      for (const el of $$('.sky,.hero-copy,.pad-pivot,.float-piece,.flight,.scene,.pad')) el.removeAttribute('style');
      $$('.ink-wave').forEach(n => n.remove());
    }
  }
  setStill(media.matches || saved()==='off');
  motion?.addEventListener('click', () => {
    setStill(!still);
    try {localStorage.setItem('ms-motion',still?'off':'on')} catch {}
    scheduleFrame();
  });
  media.addEventListener?.('change', () => {setStill(media.matches || saved()==='off'); scheduleFrame()});

  // The opening never handles pointer input or blocks a deep link.
  function skipIntro() {
    root.classList.add('no-intro');
    root.classList.remove('arrive');
    $('.intro')?.remove();
  }
  let seen=false;
  try {seen=sessionStorage.getItem('ms-sky-intro')==='1'; sessionStorage.setItem('ms-sky-intro','1')} catch {}
  if (hero && !still && !location.hash && !seen && window.scrollY<4) {
    root.classList.add('arrive');
    ['pointerdown','keydown','wheel','touchstart'].forEach(type=>addEventListener(type,skipIntro,{once:true,passive:true}));
    setTimeout(skipIntro,1700);
  } else skipIntro();

  const toggle = $('.menu-toggle');
  const nav = $('#navigation');
  function menu(open,restore=false) {
    if (!toggle || !nav) return;
    nav.classList.toggle('open',open);
    toggle.setAttribute('aria-expanded',String(open));
    toggle.setAttribute('aria-label',open ? tr('收起导航','Close menu') : tr('展开导航','Open menu'));
    if (open) $('a',nav)?.focus({preventScroll:true});
    if (restore) toggle.focus({preventScroll:true});
  }
  toggle?.addEventListener('click',()=>menu(!nav.classList.contains('open')));
  document.addEventListener('click',e=>{
    if (!toggle?.contains(e.target) && nav?.classList.contains('open')) menu(false);
  });
  document.addEventListener('keydown',e=>{
    if (e.key==='Escape' && nav?.classList.contains('open')) menu(false,true);
  });
  document.addEventListener('focusin',e=>{
    if (!e.target.closest('.header-inner') && nav?.classList.contains('open')) menu(false);
  });
  document.addEventListener('pointerdown',e=>{
    if (still || e.button!==0) return;
    const el=e.target.closest('.fx,.switch button,.circle');
    if(!el)return;
    const rect=el.getBoundingClientRect(), size=2*Math.hypot(rect.width,rect.height);
    const wave=document.createElement('i');
    wave.setAttribute('aria-hidden','true');
    wave.className='ink-wave';
    Object.assign(wave.style,{width:size+'px',height:size+'px',left:(e.clientX-rect.left)+'px',top:(e.clientY-rect.top)+'px'});
    el.append(wave);
    setTimeout(()=>wave.remove(),650);
  },{passive:true});

  if ('IntersectionObserver' in window) {
    const watched=$$('[data-reveal]');
    const enter=new IntersectionObserver(items=>{
      for (const item of items) {
        if(!item.isIntersecting)continue;
        item.target.classList.add('in');
        enter.unobserve(item.target);
      }
    },{rootMargin:'0px 0px -4% 0px'});
    watched.forEach(el=>enter.observe(el));
    root.classList.add('reveal-ready');
    const sections=$$('.site-nav a[href^="#"]').map(a=>[a,$(a.hash)]).filter(pair=>pair[1]);
    const current=new IntersectionObserver(items=>{
      for (const item of items) {
        const a=sections.find(pair=>pair[1]===item.target)?.[0];
        if(item.isIntersecting) a?.setAttribute('aria-current','location');
        else a?.removeAttribute('aria-current');
      }
    },{rootMargin:'-22% 0px -60% 0px'});
    sections.forEach(pair=>current.observe(pair[1]));
  }

  const pad=$('.pad'),sky=$('.sky'),pivot=$('.pad-pivot'),title=$('.hero-copy'),left=$('.left-cap'),right=$('.right-cap');
  const scene=$('.scene'), cinema=$('.cinema');
  let raf=0,heroHeight=0,viewHeight=0;
  const clamp=(n,low,high)=>Math.max(low,Math.min(high,n));
  function frame() {
    raf=0;
    const y=window.scrollY;
    const total=root.scrollHeight-viewHeight;
    const bounds=scene && !still ? cinema.getBoundingClientRect() : null;
    root.classList.toggle('scrolled',y>42);
    root.style.setProperty('--read',total>0 ? clamp(y/total,0,1):0);
    if(still || !hero)return;
    if(y<=heroHeight+100){
      const pct=clamp(y/heroHeight,0,1);
      sky.style.transform='translate3d(0,'+(pct*10)+'%,0) scale('+(1+pct*.095)+')';
      title.style.transform='translate3d(0,'+(pct*48)+'px,0)';
      pivot.style.transform='translate3d(-50%,'+(-pct*76)+'px,0) rotate('+(-pct*9)+'deg) scale('+(1+pct*.095)+')';
      left.style.transform='translate3d('+(-pct*55)+'px,'+(-pct*145)+'px,0) rotate('+(-pct*28)+'deg)';
      right.style.transform='translate3d('+(pct*60)+'px,'+(-pct*102)+'px,0) rotate('+(pct*35)+'deg)';
    }
    if(bounds && bounds.top<viewHeight && bounds.bottom>0){
      const progress=clamp((viewHeight-bounds.top)/(viewHeight+bounds.height),0,1);
      scene.style.setProperty('--scene-shift',(progress*9-4.5)+'%');
    }
  }
  function scheduleFrame(){if(!raf)raf=requestAnimationFrame(frame)}
  function measure(){
    heroHeight=hero?.offsetHeight||0;
    viewHeight=window.innerHeight;
    if(innerWidth>920)menu(false);
    scheduleFrame();
  }
  measure();
  addEventListener('resize',measure,{passive:true});
  addEventListener('scroll',scheduleFrame,{passive:true});
  addEventListener('load',measure,{once:true});
  if ('ResizeObserver' in window) new ResizeObserver(scheduleFrame).observe(document.body);
  if(hero) {
    const motes=$('.motes');
    for (let i=0;i<27;i++){
      const dot=document.createElement('i');
      dot.style.cssText='left:'+(3+(i*67)%93)+'%;top:'+(7+(i*31)%72)+'%;--size:'+(2+i%4)+'px;--speed:'+(3+i%6)+'s;--offset:'+(-i*.7)+'s';
      motes.append(dot);
    }
    hero.addEventListener('pointermove',e=>{
      if(still || e.pointerType==='touch') return;
      pad.style.setProperty('--rx',clamp(13-23*e.clientY/heroHeight,-9,9)+'deg');
      pad.style.setProperty('--ry',(e.clientX/innerWidth-.5)*24+'deg');
    },{passive:true});
    hero.addEventListener('pointerleave',()=>pad.removeAttribute('style'));
    pad.addEventListener('click',()=>{
      animate(pad,[{scale:1,rotate:'0deg'},{scale:.9,rotate:'-6deg',offset:.17},{scale:1.08,rotate:'4deg',offset:.6},{scale:1,rotate:'0deg'}],{duration:630,easing:'ease-in-out'});
      for (let i=0;i<14;i++) {
        const a=i*Math.PI/7, radius=i%2 ? 78:63;
        animate(motes.children[i],[{opacity:1,top:'50%',left:'50%',transform:'scale(1.7)'},{opacity:0,top:(50+Math.sin(a)*radius)+'%',left:(50+Math.cos(a)*radius*.65)+'%',transform:'scale(1)'}],{duration:690,easing:'ease-out'});
      }
    });
  }

  function swipe(node, move) {
    let start=null;
    if(!node)return;
    node.addEventListener('touchstart',e=>{
      const t=e.touches[0];
      start=e.touches.length===1?[t.clientX,t.clientY]:null;
    },{passive:true});
    node.addEventListener('touchend',e=>{
      if(!start || e.touches.length || !e.changedTouches.length)return;
      const t=e.changedTouches[0],x=t.clientX-start[0],y=t.clientY-start[1];
      start=null;
      if(Math.abs(x)>48 && Math.abs(x)>1.65*Math.abs(y))move(x<0 ? 1:-1);
    },{passive:true});
  }
  for(const deck of $$('[data-deck]')){
    const buttons=$$('[data-select]',deck),panels=$$('[data-panel]',deck);
    const handle=$('.tab-handle',deck),overlay=$('.overlay',deck);
    let index=0;
    function showPanel(open){
      if(!handle)return;
      handle.setAttribute('aria-expanded',String(open));
      overlay.inert=!open;
      cinema.classList.toggle('is-closed',!open);
    }
    function set(n,focus=false){
      index=(n+buttons.length)%buttons.length;
      showPanel(true);
      buttons.forEach((el,i)=>el.setAttribute('aria-pressed',String(index===i)));
      panels.forEach(el=>{
        el.hidden=Number(el.dataset.panel)!==index;
        el.classList.toggle('panel-in',!el.hidden);
      });
      if(focus)buttons[index].focus({preventScroll:true});
    }
    buttons.forEach((el,i)=>{
      el.addEventListener('click',()=>set(i));
      el.addEventListener('keydown',e=>{
        if(!['ArrowRight','ArrowLeft','ArrowUp','ArrowDown'].includes(e.key))return;
        e.preventDefault();
        set(i+(['ArrowRight','ArrowDown'].includes(e.key)?1:-1),true);
      });
    });
    for (const tab of $$('[data-hot]',deck)) tab.addEventListener('click',()=>set(Number(tab.dataset.hot)));
    $('.hot-close',deck)?.addEventListener('click',()=>{showPanel(false);handle.focus({preventScroll:true})});
    handle?.addEventListener('click',()=>showPanel(handle.getAttribute('aria-expanded')!=='true'));
    swipe($('[data-swipe]',deck),dir=>set(index+dir));
  }

  const dialog=$('#viewer');
  if(dialog && typeof dialog.showModal==='function'){
    let gallery=[],index=0;
    const display=$('.viewer-content img',dialog);
    const zoom=$('.zoom',dialog);
    zoom.addEventListener('click',()=>{zoom.setAttribute('aria-pressed',String(zoom.getAttribute('aria-pressed')!=='true'))});
    function show(i) {
      zoom.setAttribute('aria-pressed','false');
      index=(i+gallery.length)%gallery.length;
      const item=gallery[index],img=item.matches('img')? item : $('img',item);
      $('#image-title',dialog).textContent=item.dataset.title || img.alt;
      display.src=img.src;display.alt=img.alt;
      $('.viewer-foot span',dialog).textContent=(index+1)+' / '+gallery.length;
      for(const el of $$('.viewer-foot button',dialog))el.hidden=gallery.length<2;
      animate(display,[{opacity:.25,scale:.97},{opacity:1,scale:1}],{duration:240,easing:'ease-out'});
    }
    for (const item of $$('.tutorial figure img')){
      const link=item.closest('a');
      if(link && link.getAttribute('href')!==item.getAttribute('src'))continue;
      const trigger=link || item;
      if(!link){
        trigger.tabIndex=0;trigger.setAttribute('role','button');
        trigger.addEventListener('keydown',e=>{if(['Enter',' '].includes(e.key)){e.preventDefault();item.click()}});
      }
      trigger.dataset.view='tutorial';
    }
    for (const el of $$('[data-view]')){
      el.addEventListener('click',e=>{
        e.preventDefault();
        gallery=$$('[data-view]').filter(n=>n.dataset.view===el.dataset.view);
        show(gallery.indexOf(el));
        dialog.showModal();
      });
    }
    $('.close-image',dialog).addEventListener('click',()=>dialog.close());
    $('.prev-image',dialog).addEventListener('click',()=>show(index-1));
    $('.next-image',dialog).addEventListener('click',()=>show(index+1));
    dialog.addEventListener('click',e=>{if(e.target===dialog)dialog.close()});
    dialog.addEventListener('keydown',e=>{if(e.key==='ArrowLeft')show(index-1); if(e.key==='ArrowRight')show(index+1)});
    swipe($('.viewer-content',dialog),dir=>{ if(zoom.getAttribute('aria-pressed')==='false')show(index+dir) });
  } else {
    $$('[data-view]').forEach(el=>el.addEventListener('click',()=>{location.href=$('img',el).src}));
  }

  for (const button of $$('.copy')){
    const text=$('span',button);
    button.addEventListener('click',async()=>{
      const hash=button.dataset.hash;
      try {
        await navigator.clipboard.writeText(hash);
        text.textContent=tr('已复制','Copied');
        setTimeout(()=>text.textContent=tr('复制','Copy'),1800);
      } catch { window.prompt(tr('复制 SHA-256 校验值','Copy the SHA-256 checksum'),hash) }
    });
  }
  const film=$('#film');
  if (film && typeof film.showModal==='function') {
    const video=$('video',film), fallback=$('a',film);
    let trigger;
    for (const link of $$('[data-film]')) link.addEventListener('click',event=>{
      if(event.ctrlKey||event.metaKey||event.altKey||event.shiftKey)return;
      event.preventDefault();
      trigger=link;
      fallback.hidden=true;
      film.showModal();
      video.poster='assets/film-poster.jpg';
      video.src=link.href;
      video.play().catch(()=>{ /* Native controls remain available. */ });
    });
    video.addEventListener('error',()=>{if(film.open)fallback.hidden=false});
    $('button',film).addEventListener('click',()=>film.close());
    film.addEventListener('click',e=>{if(e.target===film)film.close()});
    film.addEventListener('close',()=>{
      video.pause();
      video.removeAttribute('src');
      video.load();
      trigger?.focus({preventScroll:true});
    });
  }
  const links=$$('[data-file]');
  if(!links.length)return;
  const tag='v2.3.7', info=$('#release-info');
  const originPrefix='/downloads/'+tag+'/';
  const mirrorPrefix='https://github.com/jianhx189/jianhx-game-stream/releases/download/'+tag+'/';
  // Keep the versioned href if the manifest is missing, stale or malformed.
  fetch(new URL('release.json?v='+tag,document.baseURI))
    .then(r=>r.ok?r.json():null)
    .then(data=>{
      if(data?.tag_name!==tag || !Array.isArray(data.assets))return;
      const pairs=links.map(el=>[el,data.assets.find(a=>a.name===el.dataset.file)]);
      if(!pairs.every(([el,a])=>a && [originPrefix+a.name,mirrorPrefix+a.name].includes(a.browser_download_url) &&
        (!el.parentElement.querySelector('[data-hash]') || el.parentElement.querySelector('[data-hash]').dataset.hash===a.sha256)))return;
      for(const [link,asset] of pairs)link.href=asset.browser_download_url;
      const date=(data.published_at||'').slice(0,10);
      if(info)info.textContent='MiniStream '+tag+(date?' · '+date:'');
    }).catch(()=>{});
})();
