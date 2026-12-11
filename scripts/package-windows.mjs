import { execFileSync } from 'node:child_process'
import { existsSync, readFileSync, renameSync, writeFileSync } from 'node:fs'
import { homedir } from 'node:os'
import { join, resolve } from 'node:path'

const { version } = JSON.parse(readFileSync('package.json', 'utf8'))
const changes = JSON.parse(readFileSync('release-notes.json', 'utf8'))[version]
if (!changes?.length) throw new Error(`请在 release-notes.json 中填写 ${version} 的更新内容。`)
const notes = changes.map(change => '- ' + change).join('\n')
const config = JSON.parse(readFileSync('src-tauri/tauri.conf.json', 'utf8'))
const cargoBin = join(process.env.CARGO_HOME || join(homedir(), '.cargo'), 'bin')
// Windows resolves PATH case-insensitively on process.env, including Git Bash's uppercase spelling.
process.env.PATH = [cargoBin, process.env.PATH].filter(Boolean).join(';')
const env = { ...process.env }
env.TAURI_SIGNING_PRIVATE_KEY ||= join(homedir(), '.tauri', 'dsticky-windows.key')
if (!process.env.TAURI_SIGNING_PRIVATE_KEY && !existsSync(env.TAURI_SIGNING_PRIVATE_KEY)) {
  throw new Error('请通过 TAURI_SIGNING_PRIVATE_KEY 指定 DNote 便签的发布签名私钥。')
}
const target = 'x86_64-pc-windows-msvc'
const host = execFileSync('rustc', ['-vV'], { env, encoding: 'utf8' })
const targetArgs = host.includes('host: ' + target) && !env.CARGO_BUILD_TARGET ? [] : ['--target', target]
execFileSync(process.execPath, ['node_modules/@tauri-apps/cli/tauri.js', 'build',
  ...targetArgs, '--bundles', 'nsis', '--ci',
  '--config', JSON.stringify({ bundle: { createUpdaterArtifacts: true } })], { env, stdio: 'inherit' })
const directory = resolve(env.CARGO_TARGET_DIR || 'src-tauri/target', targetArgs.length ? target : '', 'release/bundle/nsis')
const bundledInstaller = `${config.productName}_${version}_x64-setup.exe`
const installer = `DNote_${version}_x64-setup.exe`
if (installer !== bundledInstaller) {
  for (const suffix of ['', '.sig']) {
    renameSync(join(directory, bundledInstaller + suffix), join(directory, installer + suffix))
  }
}
const signature = readFileSync(join(directory, installer + '.sig'), 'utf8').trim()
const url = config.plugins.updater.endpoints[0].replace('/latest/download/latest.json', `/download/v${version}/${installer}`)
const manifest = { version, notes, pub_date: new Date().toISOString(), platforms: { 'windows-x86_64': { url, signature } } }
writeFileSync(join(directory, 'latest.json'), JSON.stringify(manifest, null, 2) + '\n')
console.log('Windows 发布文件已生成于', directory)
