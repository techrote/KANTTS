import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { readFile } from 'node:fs/promises'
import { pathToFileURL } from 'node:url'
const { chromium } = await import(process.env.PLAYWRIGHT_MODULE || 'playwright')
const browser = await chromium.launch({ executablePath: process.env.CHROMIUM || undefined, headless: true, args: ['--no-sandbox'] })
try {
 const context = await browser.newContext({ offline: true, acceptDownloads: true })
 const page = await context.newPage(), errors=[], network=[]
 page.on('pageerror',e=>errors.push(e.message))
 page.on('request',r=>{if(/^https?:/.test(r.url()))network.push(r.url())})
 await page.goto(pathToFileURL(process.argv[2] || 'KANTTS-Instrument.html').href)
 const render=async()=>{
   await page.locator('#render').click()
   await page.waitForFunction(()=>document.querySelector('#status').textContent.includes('ready to play'))
   const download=page.waitForEvent('download')
   await page.locator('#wav').click()
   const buf=await readFile(await (await download).path())
   assert.equal(buf.toString('ascii',0,4),'RIFF')
   assert.equal(buf.readUInt32LE(24),24000)
   assert.equal(buf.readUInt16LE(22),1)
   assert.equal(buf.readUInt32LE(40),buf.length-44)
   assert.ok(buf.length>2000)
   assert.ok(buf.subarray(44).some(b=>b!==0))
   return {hash:createHash('sha256').update(buf).digest('hex'),len:buf.length,buf}
 }
 const plain=await render()
 assert.equal((await render()).hash,plain.hash)
 await page.selectOption('#preset','bend')
 const bent=await render()
 assert.notEqual(bent.hash,plain.hash)
 assert.ok(bent.len>plain.len)
 if(process.env.SPEECH_FIXTURE){const {writeFile}=await import('node:fs/promises');await writeFile(process.env.SPEECH_FIXTURE,bent.buf)}
 const save=page.waitForEvent('download')
 await page.locator('#save').click()
 const patch=await readFile(await (await save).path())
 await page.selectOption('#preset','neutral')
 await page.locator('#open').setInputFiles({name:'patch.json',mimeType:'application/json',buffer:patch})
 await page.getByRole('status').filter({hasText:'Patch loaded'}).waitFor()
 assert.equal((await render()).hash,bent.hash)
 await page.locator('#phonemes').click()
 await page.waitForFunction(()=>document.querySelector('#ids').value.length>5)
 const phones=(await page.locator('#ids').inputValue()).split(' ')
 assert.equal(phones[0],'0'); assert.equal(phones.at(-1),'0')
 const unedited=await render()
 phones[4]=phones[4]==='29'?'17':'29'
 await page.locator('#ids').fill(phones.join(' '))
 assert.notEqual((await render()).hash,unedited.hash)
 await page.locator('#ids').fill('0 255 0')
 await page.locator('#render').click()
 await page.getByRole('status').filter({hasText:'phoneme IDs from 0–52'}).waitFor()
 assert.deepEqual(errors,[]);assert.deepEqual(network,[])
 console.log('Offline Chromium: render/download deterministic WAV, preset, patch save/reopen, editable phoneme synthesis and rejection; no network or browser errors.')
} finally {await browser.close()}
