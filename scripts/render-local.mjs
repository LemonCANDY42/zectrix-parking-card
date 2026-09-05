import { existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { basename, dirname, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import QRCode from 'qrcode';

const root = resolve(import.meta.dirname, '..');

function argument(name, fallback) {
  const index = process.argv.indexOf(name);
  return index === -1 ? fallback : process.argv[index + 1];
}

function fail(message) {
  throw new Error(message);
}

function readJson(file) {
  if (!existsSync(file)) {
    fail(`Missing ${file}. Copy config/parking-card.example.json to local/parking-card.config.json first.`);
  }
  return JSON.parse(readFileSync(file, 'utf8'));
}

function digits(value, name) {
  const output = String(value ?? '').replace(/\D/g, '');
  if (!/^1\d{10}$/.test(output)) {
    fail(`${name} must be an 11-digit mainland China mobile number.`);
  }
  return output;
}

function text(value, name, maximum) {
  const output = String(value ?? '').trim().replace(/[\r\n]+/g, ' ');
  if (!output || output.length > maximum) {
    fail(`${name} must contain 1-${maximum} characters.`);
  }
  return output;
}

function formatPhone(value) {
  return `${value.slice(0, 3)} ${value.slice(3, 7)} ${value.slice(7)}`;
}

function svgPhone(value) {
  return [`${value.slice(0, 3)} ${value.slice(3, 7)}`, value.slice(7)];
}

function messageLines(message) {
  const units = Array.from(message);
  return [units.slice(0, 11).join(''), units.slice(11, 22).join('') || ''];
}

function escapeHtml(value) {
  return String(value).replace(/[&<>'"]/g, (character) => ({
    '&': '&amp;', '<': '&lt;', '>': '&gt;', "'": '&#39;', '"': '&quot;',
  })[character]);
}

function render(file, values) {
  const source = readFileSync(file, 'utf8');
  const output = source.replace(/\{\{([A-Z0-9_]+)\}\}/g, (whole, key) => {
    if (!(key in values)) fail(`Template ${basename(file)} requests unknown token ${key}.`);
    return values[key];
  });
  if (/\{\{[A-Z0-9_]+\}\}/.test(output)) fail(`Unrendered token remains in ${basename(file)}.`);
  return output;
}

function checkUrl(value) {
  if (!value) return '';
  let parsed;
  try { parsed = new URL(value); } catch { fail('publicPageUrl must be a valid HTTPS URL or empty.'); }
  if (parsed.protocol !== 'https:') fail('publicPageUrl must use HTTPS.');
  return parsed.toString();
}

const configFile = resolve(root, argument('--config', 'local/parking-card.config.json'));
const outputDir = resolve(root, argument('--out', 'local/generated'));
const config = readJson(configFile);
const title = text(config.title, 'title', 12);
const message = text(config.message, 'message', 22);
const primary = digits(config.primaryPhone, 'primaryPhone');
const alternate = digits(config.alternatePhone, 'alternatePhone');
const publicPageUrl = checkUrl(String(config.publicPageUrl ?? '').trim());
const [primaryLineOne, primaryLineTwo] = svgPhone(primary);
const [messageLineOne, messageLineTwo] = messageLines(message);
const qrPayload = publicPageUrl || `${title}\n${message}\n请联系：${primary}\n如暂时没联系上，请联系：${alternate}`;
const qrSvg = await QRCode.toString(qrPayload, {
  type: 'svg', errorCorrectionLevel: 'Q', margin: 4,
  color: { dark: '#000000', light: '#ffffff' },
});
const values = {
  TITLE: escapeHtml(title),
  MESSAGE: escapeHtml(message),
  PRIMARY_DIGITS: primary,
  ALTERNATE_DIGITS: alternate,
  PRIMARY_FORMATTED: escapeHtml(formatPhone(primary)),
  ALTERNATE_FORMATTED: escapeHtml(formatPhone(alternate)),
  PRIMARY_LINE_ONE: primaryLineOne,
  PRIMARY_LINE_TWO: primaryLineTwo,
  MESSAGE_LINE_ONE: escapeHtml(messageLineOne),
  MESSAGE_LINE_TWO: escapeHtml(messageLineTwo),
  QR_DATA_URI: `data:image/svg+xml;base64,${Buffer.from(qrSvg).toString('base64')}`,
};

mkdirSync(outputDir, { recursive: true });
const htmlPath = resolve(outputDir, 'parking-contact.html');
const svgPath = resolve(outputDir, 'parking-card-400x300.svg');
const pngPath = resolve(outputDir, 'parking-card-400x300.png');
writeFileSync(htmlPath, render(resolve(root, 'templates/parking-contact.html.tpl'), values));
writeFileSync(svgPath, render(resolve(root, 'templates/parking-card-400x300.svg.tpl'), values));

const raster = spawnSync('rsvg-convert', ['-w', '400', '-h', '300', '-o', pngPath, svgPath], { encoding: 'utf8' });
if (raster.error?.code === 'ENOENT') {
  console.warn(`Generated ${htmlPath}\nGenerated ${svgPath}\nSkipped PNG: install rsvg-convert to rasterize locally.`);
} else if (raster.status !== 0) {
  fail(raster.stderr || 'rsvg-convert failed.');
} else {
  console.log(`Generated ${htmlPath}\nGenerated ${svgPath}\nGenerated ${pngPath}`);
}
