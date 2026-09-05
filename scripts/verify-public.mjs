import { existsSync, readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { spawnSync } from 'node:child_process';

const root = resolve(import.meta.dirname, '..');
const run = spawnSync(process.execPath, [
  'scripts/render-local.mjs', '--config', 'config/parking-card.example.json', '--out', '.tmp/example',
], { cwd: root, encoding: 'utf8' });
if (run.status !== 0) throw new Error(run.stderr || run.stdout || 'Example rendering failed.');

const html = readFileSync(resolve(root, '.tmp/example/parking-contact.html'), 'utf8');
const svg = readFileSync(resolve(root, '.tmp/example/parking-card-400x300.svg'), 'utf8');
for (const artifact of ['parking-contact.html', 'parking-card-400x300.svg', 'parking-card-400x300.png']) {
  if (!existsSync(resolve(root, '.tmp/example', artifact))) throw new Error(`Missing generated ${artifact}.`);
}
if (/\{\{[A-Z0-9_]+\}\}/.test(html) || /\{\{[A-Z0-9_]+\}\}/.test(svg)) throw new Error('Template token remained in example output.');
if (!svg.includes('viewBox="0 0 400 300"')) throw new Error('Card SVG is not 400 × 300.');
if (!svg.includes('>138 0000</text>') || !svg.includes('>0000</text>')) throw new Error('Card SVG is missing part of the placeholder primary number.');
if (!html.includes('138 0000 0000') || !html.includes('139 0000 0000')) throw new Error('Example page is missing placeholder numbers.');
console.log('Public template verification passed.');
