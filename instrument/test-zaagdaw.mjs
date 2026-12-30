// End-to-end against the unmodified ZAAGDAW 0.19 offline build.
import assert from 'node:assert/strict'
import { readFile } from 'node:fs/promises'
import { basename } from 'node:path'
import { pathToFileURL } from 'node:url'
const [html, wav] = process.argv.slice(2)
if (!html || !wav) throw Error('Usage: node instrument/test-zaagdaw.mjs ZAAGDAW.html kantts-phrase.wav')
const {chromium}=await import(process.env.PLAYWRIGHT_MODULE||'playwright')
const browser=await chromium.launch({executablePath:process.env.CHROMIUM||undefined,headless:true,args:['--no-sandbox']})
try{
 const context=await browser.newContext({offline:true,acceptDownloads:true}),page=await context.newPage(),errors=[],network=[]
 page.on('pageerror',e=>errors.push(e.message))
 page.on('request',r=>{if(/^https?:/.test(r.url()))network.push(r.url())})
 await page.goto(pathToFileURL(html).href)
 await page.locator('[data-do="tab:mixer"]').click()
 const chooser=page.waitForEvent('filechooser')
 await page.locator('[data-do="sample"]').click()
 await (await chooser).setFiles(wav)
 await page.locator('[data-do="play"]:not([disabled])').waitFor()
 await page.locator('[data-do="save"]').click()
 const d=page.waitForEvent('download')
 await page.locator('[data-do="writeScore"]').click()
 const score=JSON.parse(await readFile(await (await d).path(),'utf8'))
 assert.equal(score.clip.name,basename(wav))
 assert.ok(score.hits.some(h=>h.source==='sample'))
 const pcm=Buffer.from(score.clip.data,'base64')
 assert.ok(pcm.length>16000&&pcm.some(v=>v!==0))
 assert.ok(pcm.length/4/score.clip.rate>0&&pcm.length/4/score.clip.rate<5)
 await page.locator('[data-do="play"]').click()
 await page.locator('[data-do="play"].playing').waitFor()
 await page.locator('[data-do="stop"]').click()
 const reopen=page.waitForEvent('filechooser')
 await page.locator('[data-do="open"]').click()
 await (await reopen).setFiles({name:'speech-proof.zaag.json',mimeType:'application/json',buffer:Buffer.from(JSON.stringify(score))})
 await page.getByText('Opened '+score.name,{exact:true}).waitFor()
 assert.deepEqual(errors,[]);assert.deepEqual(network,[])
 console.log('ZAAGDAW offline workflow: KANTTS WAV imported, assigned to beat, embedded in editable score, played and reopened. Frame count: '+pcm.length/4)
}finally{await browser.close()}
