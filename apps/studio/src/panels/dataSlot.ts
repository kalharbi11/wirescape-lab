// SPDX-License-Identifier: GPL-3.0-only

/**
 * Generic access to a module's data slot (`module.data[slot]` in the patch document) for a pane.
 * A slot value is a complete JSON object. No module-specific code lives behind this interface.
 */
export interface DataSlotHost {
  /** The slot's current value in the patch document, or undefined when the patch has none. */
  get(moduleId: number, slot: string): unknown;
  /**
   * Replace the whole slot: one undoable document edit, then a live `setData` to the engine when it
   * supports it. Undo and redo restore the document and the engine gets the slot through the graph.
   */
  set(moduleId: number, slot: string, value: Record<string, unknown>, label?: string): void;
}
