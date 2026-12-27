# 妖怪ウォッチ データの導入

本体のファイル転送で以下のディレクトリを作成し、**手元で取得したデータ**を配置する。

| メニュー | フォルダ | 形式 |
|---|---|---|
| 妖怪アーク | /yokai/ark | 内蔵5種＋外部NTAG213 180-byte .bin |
| 妖聖剣 | /yokai/sword | 内蔵6種＋外部NTAG213 180-byte .bin |
| 妖怪Yメダル | /yokai/y | NTAG213 180-byte .bin |
| 妖怪メダル | /yokai/medal | NTAG213 180-byte .bin または QR の生ペイロード .qr |
| 分類未確認 | /yokai/unclassified | 内蔵482種＋未収録13種、外部NTAG213 180-byte .bin |

QR は画像ではなく、実物から復号した元のバイト列をそのまま保存する。
128 バイトまで。改行や BOM を追加しない。QR の形式・内容が特定ゲームで
認識されるかは実機で別途確認する。未知の形式を推測して生成しない。

NFC は UID と BCC を検査して既存 Chameleon NTAG213 エンジンで送信する。
一時 RAM を使用し、既存カードスロットや元のファイルには書き戻さない。
署名のない180バイトダンプでは元の署名を再現できない。
本体での NFC/QR 認識・他の NFC アプリとの切り替えは未検証。

## 妖怪メダルQR報酬DB

`python3 fw/scripts/yokai_medal_db_gen.py` で、6作品の版別QDB1を生成する。ZIP内のyokai/medal/以下を転送する。公開解析の報酬表から代表種類番号を選んだもので、物理メダルのスキャンデータや正式商品一覧ではない。重なる範囲は先行行を優先し、受取対象外と特殊QRを除外する。個体番号は既定0000で、同一コードの使用可否はゲームの保存状態に依存する。実機の読み取り・受け取りは未検証。ライセンスと取得コミットはdataに収録。ファームウェアは16件ずつ読み込み、全DBをRAM展開しない。

## 妖怪ウォッチ4++ v2.2.0 内蔵NFC種別DB

名称の元資料は `yw4_names_v220.zip`（SHA-256:
`92c155ff18a070efd4eedc92d64a70e7fa8c2a01a45e12d12b40af6c7bf64a77`）。
NFC_INFO 506件の種別IDは `yw4_nfc_v220_named.json`、分類と元のBINは
`allmiibo_yokai_import.zip` の index.csv および180バイトの試験イメージから取得した。
名称候補116件は商品名・妖怪名・報酬名のいずれかであり、商品との対応が未確認の
ものは分類未確認に置く。残りは3文字のコードで表示する。

元のBINがある493件は全て元UIDと全180バイトを保持。ビルド時に
`fw/scripts/yw4_catalog_gen.py` が元の画像と一致することをSHA-256で検証し、
共通部分を省いた58バイト/件の読み取り専用DBを生成する。
選択時には暗号演算やUID変更を行わず、180バイトの元画像を復元する。
ペイロード合計28,594バイト（非圧縮88,740バイト）。商品名と索引は別。
全データは仮想タグ用の合成済み試験イメージであり、物理タグのダンプではない。

13件（M3I、M3J、M3K、M3L、M3M、M3N、M3P、M3Q、M3R、M3S、
M3T、M3U、M3V）は元の生成式の番号範囲外でBINが存在しないため、
一覧のみ表示し、NFC送信は行わない。推測したデータは作成しない。
外部BINの読み込み機能は維持する。Yメダルの実物種別との対応は未確認。
全493件のC復元結果を元ZIPのBINとバイト単位で照合済み。
ファームウェアのリンク容量、LCD/OLEDでの表示とゲーム実機認識は別途検証が必要。

## Catalog review v5.1 and integrated UI

The existing archived payloads and UIDs are unchanged. The review classifies 329 Arc, 6 swords, 134 Y medals and 37 unresolved IDs; 172 labels are available (including game reward/name candidates). Arc and Y medal assignments based on shared lottery tables are provisional, not verified physical products. NFC IDs remain distinct even when names match. M7Y and MBL retain the distinct Shadow Color / Hagure labels. Missing 13 BIN entries remain unavailable. Both the legacy Amiibo file browser and Amiibo Database open a single hidden Yo-kai Watch app; the original launch order and existing file browser remain intact. The app is loaded only on demand. No bootloader, SoftDevice, settings layout or signing key changes.

## Daily linking shortcut

The first Yo-kai menu item is a filtered view of 40 records with NFC_INFO field 3 set to 1 in the v2.2.0 extraction. The daily interpretation is corroborated by matching the specific reward names listed in https://kakkon.net/arc-interlocking/; not every item has been tested in the actual game. This is a shortcut, not a reset or change to the game's limits. No payload or UID is duplicated or changed. All 40 have archived images. The daily view shares the existing paginated list and retains selection after closing a detail. Corrected 11 product names using the article's reward-to-product correspondence, including the two swords previously categorized as arcs and three god arcs previously unresolved. New counts: 330 arcs, 8 swords, 134 Y medals, 34 unresolved. The remaining candidate names and types are unchanged.


## Daily catalog name review

The five consecutive records MJF–MJJ share the same base and additional lottery references. MJG and MJJ have the direct rewards 幻獣聖槍・翠玉 and 幻龍具足・青藍 respectively. The DX Yo-kai Watch Animas came with five daily-linkable beast discs, so these records are grouped as provisional 幻獣ディスク, with 麒麟 and 蒼龍 marked candidates and the remaining three individually unresolved. See https://hobby.dengeki.com/news/846104/ and https://kakkon.net/animas-dx-watche/. The exact physical code-to-disc mapping is not verified. Y medal labels derived from reward/rarity matches are explicitly marked candidates; MMV and MOZ carry reward-group descriptions rather than invented product names. MMV has 霊剣 断絶丸 and 九尾のレイピア in its limited table, and MOZ has オロチ8ヘッド and 霊剣 断絶丸. The label sources include https://kakkon.net/arc-interlocking/, https://kakkon.net/a-watch-commentary/, https://www.mtwildwood.net/ja/medals/sets/y-medal-overdrive and https://www.mtwildwood.net/ja/medals/sets/y-medal-promo-misc. Counts now 330 arcs, 8 swords, 129 Y medals, 34 unresolved, 5 beast discs. The 40-entry shortcut is unchanged. Public game analysis at https://github.com/mar1mo-41414/switch-youkaiwatch4-medal/blob/main/docs/ANALYSIS.md describes used UID lists, but its field-17 interpretation conflicts with the extracted ROM distribution (208 nonzero entries; only one also has field 3 == 1). Do not change daily classification based on that field without verifying game code. No UID behavior or payload changes.

## Display name policy

User-requested display order for the five beast discs: MJF 朱雀, MJG 麒麟, MJH 玄武, MJI 白虎, MJJ 蒼龍. This is an assumed mapping rather than a physical-tag verification. Candidate suffixes are removed from display labels only; the uncertainty noted above remains. No payload/UID change.

## Early arc images

The previous generator excluded IDs below 28652 because its printed-number formula returned a negative value. The upstream game analysis and `work/make_nfc.py` use `0000` for this unused field: https://github.com/mar1mo-41414/switch-youkaiwatch4-medal/blob/main/work/make_nfc.py. The 13 ROM-defined early IDs now have fixed, distinct synthetic UID images; the first 13 are not physical-tag dumps and have not been tested in the actual game. All 493 previous images and UIDs are unchanged, with separate aggregate SHA-256 validation for the archived and complete sets. No runtime randomization or bootloader change. MBY remains unchanged; offline validation of its archived image and ROM reward succeeded, but the physical read failure has not been reproduced.

## NFC anticollision repair

NXP AN10927 section 2.2 forbids UID3 = 0x88 for a seven-byte UID. Exactly two of the 506 source UIDs violate this: MBY (white tiger sword) and MCL (otter). The source manifests and aggregate image checks remain unchanged. The generator corrects the reserved byte to 0x89 only for these two entries, reconstructs their associated data, rejects duplicate active UIDs, and asserts the exact repair set. The other 504 images are unchanged. Imported invalid UIDs are rejected by the existing dump validation. Physical NFC retest is required.

## Unified NFC emulator menu

A lightweight hub (new app ID 11) replaces the visible legacy emulator and database launcher icons. The original IDs 2/3/10 remain registered as hidden backends so existing stored data, settings layouts and retained app IDs are not renumbered. The hub opens Yo-kai Watch, the stock Amiibo database, or the legacy external file browser, and backend root exits return to the hub. AmiiboLink, card emulator, BLE and settings remain separate. The root file browser no longer lists the internal key file or AmiiboLink folder, but neither is deleted. The menu does not change any NFC encoding or payload. List destruction stops all three animations and frees both strings to avoid leaks and stale animation callbacks during repeated transitions.

## Database-style operations

The unified hub keeps the original Amiibo Database backend. Yo-kai Watch now uses the same stock text input widget for case-insensitive NFC code search across all 506 entries and a separate detail action list. The center button opens the detail menu for built-in NFC entries; its manual ID reset validates the old payload, regenerates only UID-dependent fields using existing SDK crypto and random functions, and keeps changes in RAM until leaving the detail. All original archive data and external files remain untouched. A game may still enforce separate reward limits. QR and imported tags use the original direct-back interaction; no reset is offered for them. Favorites, saved custom IDs and full backend refactor are not included yet. Hardware verification remains required.

## Persistent catalog operations

Yo-kai favorites are code-keyed marker files. Auto UID generation is opt-in and persisted separately; it applies on opening a built-in entry (not during a radio transaction). Saved virtual tags are distinct code-and-UID BINs under /yokai/data, never overwriting existing files. Saved entries keep their UID when opened, even if auto generation is enabled. The selected saved file can be explicitly removed. Both databases use shared exact-length VFS write primitives. Existing physical imports, QR entries and original catalog images are unchanged. Hardware and filesystem testing remains required.

## Database-first root and automatic field-loss regeneration

The visible launcher now opens stock app_amiidb with an appended unified root scene. The prior hub is hidden and existing app/scene IDs are preserved. Stock Amiibo detail, favorites, search and saved-slot views remain in that application. Yo-kai and legacy file handlers are separate protocol adapters, using common VFS helpers. The Yo-kai auto option also observes the stock Chameleon RF field state from the main loop; after an observed active field disappears it regenerates the active built-in tag and updates the UID display. This is a field-loss heuristic, not a confirmed game-read callback. Saved entries retain their UID unless explicitly reset. NFC and filesystem hardware behavior have not yet been verified.

## Medetai Enma

M9D is Medetai Enma (Fanbook 10, A212N/A212), identified by matching the product's printed number at https://www.suruga-ya.jp/product/detail/607144730 to the explicit NFC code at https://www.mtwildwood.net/ja/medals/medal/arc-k-others-enma-jibanyan-komasan-whisper. The publisher describes Karma as a separate bonus download code; the extracted NFC reward tables contain no Karma entry. No claim that the synthetic tag unlocks that weapon is made.

## Yo-kai Gakuen Y (Y-Medal) catalog and dedicated menu

Added a dedicated `妖怪学園Y` entry in the unified root menu (`amiidb_scene_main.c` and `app_nfc_hub.c`) backed by the existing `MINI_APP_ID_YOKAI` app without adding a new app ID or changing settings layouts. Extracted all 240 Y-medals (`MKK`–`MVQ`, IDs 29252–29654) from `nfc_lottery_config.cfg.bin` and `medal_text.cfg.bin`:

- **129 overlapping Y-medals** (`MKK`–`MQF`): preserved all archived UIDs/payloads and updated labels from provisional/blank names to official `medal_text.cfg.bin` names.
- **111 YGY-only Y-medals** (`MQG`–`MVQ`): added with fixed distinct synthetic UIDs (`[ygy_uids]`, verified via `YGY_UID_HASH` and `YGY_IMAGE_HASH`, all conforming to ISO/IEC 14443-3A with `UID3 != 0x88`). Two names exceeding the 59-byte UTF-8 display limit (`MSB`, `MV4`) use half-width `&` / shortened form.
- **Menu organization**: `毎日連動 (36)` (`NFC_INFO` field 3 == 1: 23 DX medals + 13 daily henshin medals), `種別ID検索`, `お気に入り` (bitmap expanded from 64 to 80 bytes for 617 entries), `マイ妖怪`, and the 8 official categories (`変身メダル`, `召喚メダル`, `コマンドメダル`, `アイテムメダル`, `ミステリアルメダル`, `学園メダル`, `宇宙人メダル`, `DXメダル`), plus `/yokai/y` external `.bin` fallback.
- Real-hardware recognition of the 111 synthetic YGY-only images on Yo-kai Gakuen Y remains to be verified on device.
