import { globSync } from 'node:fs';
import { dirname, relative } from 'node:path';

export const examples = Object.fromEntries(
  globSync('upstream/*/*/index.ts').map(file => [relative('upstream', dirname(file)), file])
);
if (!Object.keys(examples).length) throw new Error('No TypeGPU examples found');
