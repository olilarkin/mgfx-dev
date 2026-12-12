import { build } from 'esbuild';
import typegpu from 'unplugin-typegpu/esbuild';
import { resolve } from 'node:path';
import { examples } from './examples.mjs';

const entry = process.argv[2];
await build({
  entryPoints: entry ? { custom: entry } : examples,
  nodePaths: [resolve('node_modules')],
  outdir: 'dist',
  bundle: true,
  format: 'esm',
  plugins: [typegpu()],
});
