import { ImageManipulator, SaveFormat } from "expo-image-manipulator";
import * as ImagePicker from "expo-image-picker";

/** Side of the saved picture, in pixels: enough for the largest avatar on a dense screen. */
const SIDE = 256;
/** The server's limit for a picture (limits::maxAvatar). */
export const MAX_AVATAR_LENGTH = 48 * 1024;

export class AvatarTooLargeError extends Error {}

/**
 * Lets the user choose a picture, then makes it a small square JPEG data URL, the form the server
 * stores. Returns null when the user cancels.
 */
export async function pickAvatar(): Promise<string | null> {
    const picked = await ImagePicker.launchImageLibraryAsync({
        mediaTypes: ["images"],
        allowsEditing: true,
        aspect: [1, 1],
        quality: 1,
    });
    const asset = picked.canceled ? undefined : picked.assets[0];
    if (!asset) return null;

    const context = ImageManipulator.manipulate(asset.uri);
    // The system editor crops to a square on iOS and Android, not on the web.
    const side = Math.min(asset.width, asset.height);
    if (side > 0 && asset.width !== asset.height)
        context.crop({
            originX: Math.floor((asset.width - side) / 2),
            originY: Math.floor((asset.height - side) / 2),
            width: side,
            height: side,
        });
    context.resize({ width: SIDE, height: SIDE });
    const image = await context.renderAsync();

    for (const compress of [0.7, 0.5, 0.3]) {
        const { base64 } = await image.saveAsync({ format: SaveFormat.JPEG, compress, base64: true });
        const url = `data:image/jpeg;base64,${base64 ?? ""}`;
        if (base64 && url.length <= MAX_AVATAR_LENGTH) return url;
    }
    throw new AvatarTooLargeError("picture too large");
}
