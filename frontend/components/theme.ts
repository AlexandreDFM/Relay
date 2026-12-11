import { useColorScheme } from "nativewind";

export const palette = {
    light: {
        text: "#0f172a",
        muted: "#64748b",
        background: "#ffffff",
        card: "#f8fafc",
        border: "#e2e8f0",
        tint: "#2f80ed",
        danger: "#dc2626",
    },
    dark: {
        text: "#f1f5f9",
        muted: "#94a3b8",
        background: "#0f172a",
        card: "#1e293b",
        border: "#334155",
        tint: "#60a5fa",
        danger: "#f87171",
    },
} as const;

export type Palette = (typeof palette)["light"] | (typeof palette)["dark"];

/** Colors for components that cannot use Tailwind classes (icons, navigation). */
export function useColors(): Palette {
    const { colorScheme } = useColorScheme();
    return colorScheme === "dark" ? palette.dark : palette.light;
}
