// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

import i18n from "i18next";
import { afterAll, describe, expect, it, vi } from "vitest";
import "../../i18n";
import { useDirection } from "../useDirection";

vi.mock("react-i18next", async (importOriginal) => ({
  ...(await importOriginal<typeof import("react-i18next")>()),
  useTranslation: () => ({ i18n }),
}));

describe("useDirection", () => {
  afterAll(() => i18n.changeLanguage("en"));

  it.each([
    "ar-SA",
    "he",
    "he-IL",
    "ur",
    "ur-PK",
  ])("is rtl for %s", async (lang) => {
    await i18n.changeLanguage(lang);
    expect(useDirection()).toEqual({ isRTL: true, direction: "rtl" });
  });

  it.each(["en", "de-DE", "hr-HR"])("is ltr for %s", async (lang) => {
    await i18n.changeLanguage(lang);
    expect(useDirection()).toEqual({ isRTL: false, direction: "ltr" });
  });
});
