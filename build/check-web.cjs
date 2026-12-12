const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

function combined(directory, enabled) {
  const ui = fs.readFileSync(path.join(directory, 'ui.js'), 'utf8');
  const lyrics = enabled ? fs.readFileSync(path.join(directory, 'amll.js'), 'utf8') : '';
  const native = fs.readFileSync(path.resolve(__dirname, '../src/web_assets.cpp'), 'utf8');
  const wrapper = native.match(/async function runAMLL\([^)]*\)\{/);
  if (!wrapper) throw new Error('Missing AMLL host');
  return `(() => {const context=window.testContext;\n${ui}\n${wrapper[0]}\n${lyrics}\n}\n})();`;
}

if (require.main === module) {
  for (const enabled of [true, false]) new vm.Script(combined(process.argv[2], enabled));
}
module.exports = combined;
