export type Language = "fr" | "en";

export const languages: Language[] = ["fr", "en"];

/** Language of the device, French or English (default). */
export function deviceLanguage(): Language {
    try {
        const locale = Intl.DateTimeFormat().resolvedOptions().locale.toLowerCase();
        return locale.startsWith("fr") ? "fr" : "en";
    } catch {
        return "en";
    }
}

export function localeOf(language: Language): string {
    return language === "fr" ? "fr-FR" : "en-US";
}
