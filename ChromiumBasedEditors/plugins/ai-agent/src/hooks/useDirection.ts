/*
 * SPDX-FileCopyrightText: Euro-Office contributors
 * Modified by Euro-Office contributors, see MODIFICATIONS.txt
 */

import { useTranslation } from "react-i18next";

const RTL_LANGUAGES = ["ar-SA", "he", "ur"];

export const useDirection = () => {
  const { i18n } = useTranslation();

  const isRTL = RTL_LANGUAGES.includes(i18n.resolvedLanguage ?? i18n.language);
  const direction = isRTL ? "rtl" : "ltr";

  return { isRTL, direction };
};
