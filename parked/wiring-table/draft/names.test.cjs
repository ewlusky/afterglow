// every file must read in strict mode: two functions of one name in the table's block would otherwise hide each other without a word
const fs = require('fs'), vm = require('vm'); let bad = 0;
for (const f of fs.readdirSync(__dirname).filter((f) => f.endsWith('.js'))) try { new vm.Script("'use strict';" + fs.readFileSync(__dirname + '/' + f, 'utf8')); console.log('ok  ', f); } catch (e) { bad++; console.log('FAIL', f, e.message); }
process.exit(bad ? 1 : 0);
