import { create } from "zustand";

import { deviceLanguage, type Language } from "@/lib/language";
import { getItem, setItem } from "@/lib/storage";

export type ThemePreference = "system" | "light" | "dark";

interface PreferencesState {
    theme: ThemePreference;
    language: Language;
    hydrated: boolean;
    hydrate: () => Promise<void>;
    setTheme: (theme: ThemePreference) => void;
    setLanguage: (language: Language) => void;
}

const KEY = "relay.preferences";

export const usePreferences = create<PreferencesState>((set, get) => ({
    theme: "system",
    language: deviceLanguage(),
    hydrated: false,

    hydrate: async () => {
        try {
            const raw = await getItem(KEY);
            if (raw) {
                const saved = JSON.parse(raw) as Partial<Pick<PreferencesState, "theme" | "language">>;
                set({
                    theme: saved.theme ?? get().theme,
                    language: saved.language ?? get().language,
                });
            }
        } catch {
            // Corrupted preferences: keep the defaults.
        }
        set({ hydrated: true });
    },

    setTheme: (theme) => {
        set({ theme });
        void persist(get());
    },

    setLanguage: (language) => {
        set({ language });
        void persist(get());
    },
}));

function persist(state: PreferencesState) {
    return setItem(KEY, JSON.stringify({ theme: state.theme, language: state.language }));
}
