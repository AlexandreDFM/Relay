import { forwardRef, type ReactNode } from "react";
import {
    ActivityIndicator,
    Image,
    Modal,
    Pressable,
    Text,
    TextInput,
    View,
    type PressableProps,
    type TextInputInstance,
    type TextInputProps,
} from "react-native";

import { useColors } from "./theme";

// ---- Button ----

type ButtonVariant = "primary" | "secondary" | "danger";

const buttonClasses: Record<ButtonVariant, string> = {
    primary: "bg-brand-500 active:bg-brand-600",
    secondary: "bg-slate-200 active:bg-slate-300 dark:bg-slate-700 dark:active:bg-slate-600",
    danger: "bg-red-600 active:bg-red-700",
};

const buttonTextClasses: Record<ButtonVariant, string> = {
    primary: "text-white",
    secondary: "text-slate-900 dark:text-slate-100",
    danger: "text-white",
};

interface ButtonProps extends Omit<PressableProps, "children"> {
    title: string;
    variant?: ButtonVariant;
    loading?: boolean;
    className?: string;
}

export function Button({ title, variant = "primary", loading, disabled, className = "", ...props }: ButtonProps) {
    const inactive = disabled || loading;
    return (
        <Pressable
            accessibilityRole="button"
            accessibilityState={{ disabled: !!inactive, busy: !!loading }}
            disabled={inactive}
            className={`min-h-11 flex-row items-center justify-center rounded-xl px-4 py-3 ${buttonClasses[variant]} ${inactive ? "opacity-50" : ""} ${className}`}
            {...props}
        >
            {loading ? (
                <ActivityIndicator color={variant === "secondary" ? undefined : "#fff"} />
            ) : (
                <Text className={`text-base font-semibold ${buttonTextClasses[variant]}`}>{title}</Text>
            )}
        </Pressable>
    );
}

// ---- TextField ----

interface TextFieldProps extends TextInputProps {
    label?: string;
    className?: string;
}

export const TextField = forwardRef<TextInputInstance, TextFieldProps>(function TextField(
    { label, className = "", ...props },
    ref,
) {
    const colors = useColors();
    return (
        <View className={className}>
            {label ? (
                <Text className="mb-1 text-sm font-medium text-slate-600 dark:text-slate-300">{label}</Text>
            ) : null}
            <TextInput
                ref={ref}
                accessibilityLabel={label ?? props.placeholder}
                placeholderTextColor={colors.muted}
                className="min-h-11 rounded-xl border border-slate-300 bg-white px-3 py-2 text-base text-slate-900 dark:border-slate-600 dark:bg-slate-800 dark:text-slate-100"
                {...props}
            />
        </View>
    );
});

// ---- Avatar ----

const avatarColors = ["bg-sky-500", "bg-emerald-500", "bg-amber-500", "bg-rose-500", "bg-violet-500", "bg-teal-500"];

interface AvatarProps {
    name: string;
    id?: number;
    /** Profile picture (a data URL); the initials show without one. */
    uri?: string | null;
    online?: boolean;
    size?: "sm" | "md" | "lg";
}

const avatarSizes = { sm: "h-8 w-8", md: "h-11 w-11", lg: "h-24 w-24" };
const avatarText = { sm: "text-xs", md: "text-base", lg: "text-3xl" };

export function Avatar({ name, id = 0, uri, online, size = "md" }: AvatarProps) {
    const initials =
        name
            .split(/\s+/)
            .filter(Boolean)
            .slice(0, 2)
            .map((part) => part[0]?.toUpperCase())
            .join("") || "?";
    return (
        <View className={`${avatarSizes[size]}`}>
            {uri ? (
                <Image
                    source={{ uri }}
                    accessibilityIgnoresInvertColors
                    className={`${avatarSizes[size]} rounded-full bg-slate-200 dark:bg-slate-700`}
                />
            ) : (
                <View
                    className={`${avatarSizes[size]} items-center justify-center rounded-full ${avatarColors[Math.abs(id) % avatarColors.length]}`}
                >
                    <Text className={`${avatarText[size]} font-bold text-white`}>{initials}</Text>
                </View>
            )}
            {online !== undefined ? (
                <View
                    accessibilityLabel={online ? "online" : "offline"}
                    className={`absolute bottom-0 right-0 h-3 w-3 rounded-full border-2 border-white dark:border-slate-900 ${online ? "bg-emerald-500" : "bg-slate-400"}`}
                />
            ) : null}
        </View>
    );
}

// ---- Layout helpers ----

export function SectionTitle({ children }: { children: ReactNode }) {
    return (
        <Text className="px-4 pb-2 pt-6 text-xs font-semibold uppercase tracking-wider text-slate-500 dark:text-slate-400">
            {children}
        </Text>
    );
}

export function EmptyState({ children }: { children: ReactNode }) {
    return (
        <View className="items-center justify-center p-8">
            <Text className="text-center text-slate-500 dark:text-slate-400">{children}</Text>
        </View>
    );
}

export function Badge({ count }: { count: number }) {
    if (count <= 0) return null;
    return (
        <View className="min-w-5 items-center rounded-full bg-brand-500 px-1.5 py-0.5">
            <Text className="text-xs font-bold text-white">{count > 99 ? "99+" : count}</Text>
        </View>
    );
}

// ---- ConfirmDialog ----

interface ConfirmDialogProps {
    visible: boolean;
    message: string;
    confirmLabel: string;
    cancelLabel: string;
    onConfirm: () => void;
    onCancel: () => void;
}

export function ConfirmDialog({
    visible,
    message,
    confirmLabel,
    cancelLabel,
    onConfirm,
    onCancel,
}: ConfirmDialogProps) {
    return (
        <Modal animationType="fade" transparent visible={visible} onRequestClose={onCancel}>
            <View className="flex-1 items-center justify-center bg-black/50 p-6">
                <View className="w-full max-w-sm rounded-2xl bg-white p-6 dark:bg-slate-800">
                    <Text className="mb-6 text-center text-base text-slate-900 dark:text-slate-100">{message}</Text>
                    <View className="flex-row gap-3">
                        <Button
                            testID="confirm-dialog.cancel"
                            className="flex-1"
                            variant="secondary"
                            title={cancelLabel}
                            onPress={onCancel}
                        />
                        <Button
                            testID="confirm-dialog.confirm"
                            className="flex-1"
                            variant="danger"
                            title={confirmLabel}
                            onPress={onConfirm}
                        />
                    </View>
                </View>
            </View>
        </Modal>
    );
}
