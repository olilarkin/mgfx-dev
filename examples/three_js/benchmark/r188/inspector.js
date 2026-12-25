import { InspectorBase } from 'three/webgpu';
import { GUI } from './ui.js';

export class Inspector extends InspectorBase {
    createParameters() { return new GUI(); }
    hide() {}
    get domElement() { return document.createElement('div'); }
}
