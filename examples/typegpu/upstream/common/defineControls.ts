// MGFX host for the TypeGPU docs examples. Some shaders rely on the docs
// panel invoking the change handlers once before their first draw.
type Control =
  | { onButtonClick(): void }
  | { initial: number; min: number; max: number; step: number; onSliderChange(value: number): void }
  | { initial: unknown; onVectorSliderChange(value: unknown): void }
  | { initial: unknown; onColorChange(value: unknown): void };

export function defineControls<T extends Record<string, Control>>(controls: T) {
  const buttons: (() => void)[] = [];
  const sliders: ((direction: number) => void)[] = [];
  for (const [name, control] of Object.entries(controls)) {
    if ('onButtonClick' in control) {
      buttons.push(() => control.onButtonClick());
      console.log(buttons.length % 10, name);
    } else if ('onSliderChange' in control) {
      let value = control.initial;
      control.onSliderChange(value);
      sliders.push(direction => {
        value = Math.max(control.min, Math.min(control.max, value + direction * control.step));
        control.onSliderChange(value);
        console.log(name, value);
      });
    } else if ('onColorChange' in control) {
      control.onColorChange(control.initial);
    } else {
      control.onVectorSliderChange(control.initial);
    }
  }

  let selected = 0;
  window.addEventListener('keydown', ({ key }) => {
    if (/^[0-9]$/.test(key)) buttons[(Number(key) + 9) % 10]?.();
    if (!sliders.length) return;
    if (key === 'ArrowUp' || key === 'ArrowDown') {
      selected = (selected + (key === 'ArrowUp' ? -1 : 1) + sliders.length) % sliders.length;
      sliders[selected](0);
    }
    if (key === 'ArrowLeft' || key === 'ArrowRight') sliders[selected](key === 'ArrowLeft' ? -1 : 1);
  });
  return controls;
}
