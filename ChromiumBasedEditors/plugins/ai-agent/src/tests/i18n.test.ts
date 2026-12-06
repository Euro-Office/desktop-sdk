// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

import i18n from "i18next";
import { describe, expect, it } from "vitest";
import "../i18n";
import hr from "../translations/hr.json";

const translationFiles = Object.keys(
  import.meta.glob("../translations/*.json")
);

describe("i18n", () => {
  it("registers every bundled translation file", () => {
    const registered = new Set(
      Object.values(i18n.options.resources ?? {}).map((r) => r.translation)
    );

    expect(registered.size).toBe(translationFiles.length);
  });

  it("serves Croatian strings", () => {
    expect(i18n.getFixedT("hr")("Settings")).toBe(hr.Settings);
  });
});
