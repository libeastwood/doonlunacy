const { chromium }=require('playwright');
(async()=>{
  const browser=await chromium.launch({headless:true,args:['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
  try {
    const page=await browser.newPage({viewport:{width:1100,height:800}});
    const errors=[];
    page.on('pageerror',e=>errors.push(String(e)));
    page.on('requestfailed',r=>errors.push(r.url()+': '+r.failure()?.errorText));
    page.on('console',m=>{console.log(m.type(),m.text());if(m.type()==='error'&&/SCRIPT ERROR|Parse Error|WebAssembly|abort\(/i.test(m.text()))errors.push(m.text());});
    const sdl=page.waitForResponse(r=>r.url().endsWith('/sdl-field.wasm')&&r.ok(),{timeout:120000});
    const godot=page.waitForResponse(r=>r.url().endsWith('/godot/engine.bin')&&r.ok(),{timeout:120000});
    const pck=page.waitForResponse(r=>r.url().endsWith('/godot/index.pck')&&r.ok(),{timeout:120000});
    await page.goto('http://127.0.0.1:8765/');
    await Promise.all([sdl,godot,pck]);
    await page.waitForFunction(()=>window.DoonWeb?.inspect()?.ready,{},{timeout:120000});
    await page.getByRole('button',{name:'Pause (F6)'}).click();
    const initial=await page.evaluate(()=>window.DoonWeb.inspect().state);
    if(!initial.paused||initial.view!==0)throw Error('SDL3 is not initial owner');
    await page.screenshot({path:process.env.RUNNER_TEMP+'/sdl.png'});
    for(let i=0;i<100;i++){
      await page.locator('#switch').click();
      const current=await page.evaluate(()=>window.DoonWeb.inspect().state);
      if(current.digest!==initial.digest||current.tick!==initial.tick||current.selected!==initial.selected||
          current.transitions!==i+1||current.view!==(i+1)%2)throw Error('handoff changed simulation: '+JSON.stringify(current));
      const vis=await page.locator('#godot').evaluate(e=>getComputedStyle(e).opacity);
      if(vis!==(current.view?'1':'0'))throw Error('wrong active canvas');
      if(i===0){
        await page.waitForFunction(d=>window.DoonWeb.inspect().ack?.digest===d,initial.digest);
        await page.frameLocator('#godot').locator('canvas').waitFor({state:'visible',timeout:120000});
        await page.screenshot({path:process.env.RUNNER_TEMP+'/godot.png'});
      }
    }
    await page.locator('#switch').click();
    const authority=await page.evaluate(()=>window.DoonWeb.inspect().state);
    if(authority.view!==1)throw Error('Godot did not acquire authority');
    await page.locator('#pause').click();
    const ordered=await page.evaluate(()=>{window.DoonWeb.select(11);return window.DoonWeb.move(11,0,0);});
    if(!ordered)throw Error('Godot order rejected');
    const tick=await page.evaluate(()=>window.DoonWeb.inspect().state.tick);
    await page.waitForFunction(t=>window.DoonWeb.inspect().state.tick>t+2,tick);
    await page.locator('#switch').click();
    const after=await page.evaluate(()=>window.DoonWeb.inspect().state);
    if(after.view!==0||after.selected!==11||after.actors.find(a=>a[0]===11)[3]!==0)throw Error('SDL did not retain Godot selection/order');
    if(await page.evaluate(()=>window.DoonWeb.move(11,256,256)))throw Error('inactive Godot accepted order');
    if(errors.length)throw Error(errors.join('\n'));
    console.log('100 paused handoffs preserved tick/digest/selection; Godot order and selection persisted when SDL resumed.');
  } finally {await browser.close();}
})().catch(e=>{console.error(e);process.exit(1);});
