"""Encode short UI labels to match font.txt in the local Japanese data CPK."""
import sys
labels = """こっち向いて Baby
Yellow
カラフル×メロディ
初音ミクの激唱
炉心融解
Just Be Friends
初音ミクの消失
StargazeR
金の聖夜霜雪に朽ちて
右肩の蝶 -39's Giving Day Edition-
あなたの歌姫
星屑ユートピア
えれくとりっく・えんじぇぅ
タイムリミット
melody...
いろは唄
カラフル×セクシィ
SPiCa -39's Giving Day Edition-
ルカルカ★ナイトフィーバー
歌に形はないけれど
裏表ラバーズ
＊ハロー、プラネット。(I.M.PLSE-EDIT)
那由他の彼方まで
孤独の果て
パズル
Palette
千年の独奏歌(DIVA edit)
忘却心中
結ンデ開イテ羅刹ト骸
ローリンガール
Starduster
パラジクロロベンゼン
番凩
ねこみみスイッチ
積乱雲グラフィティ
リンリンシグナル -Append Mix-
はちゅねのリズムゲーム講座""".splitlines()
home = ['リズムゲーム','キャラクターセレクト','DIVAルーム','ショップ','プレイレコード','エディット','アドホック','オプション','セーブ','タイトルへ戻る']
other = ['フリープレイ','ハイスコア','リズムゲームをプレイする','ことができます。','キャラクターを選択します。','移動','決定','戻る','難易度','曲選択','スタート','未対応','変更','をプレイします','はい','いいえ','キャラセレクト']
other += ['本ゲームはオートセーブ機能に対応しています。','オートセーブ中にはＳＤカードへのアクセスが','発生しますので、その間は記録メディアを抜いたり、','本体の電源を切ったりしないでください。','確認']
other += ["チュートリアル","エクストラ","保存しました","保存に失敗しました","選択","キャンセル","次へ","ロード","保存","データ削除","キャラ/カメラ位置リセット","キャラ回転/ズーム","デフォルト","ヘルプアイテム","キャラクターセレクト","試聴","PV鑑賞"]
home_en = ['Rhythm Game','Character Select','DIVA Room','Shop','Play Records','Edit','Ad Hoc','Options','Save','Return to Title']
words_en = ['Free Play','HIGH SCORE','Play rhythm games','and PVs.','Select character.','MOVE','OK','BACK','Difficulty','Song Select','Start','Not supported','Change','Play this song','Yes','No','Char. Select']
words_en += ['This game supports autosave.','Do not remove the SD card or','turn off the power while','autosave is in progress.','OK']
words_en += ['Tutorial','Extra','SAVED','SAVE FAILED','SELECT','CANCEL','NEXT','LOAD','SAVE','DELETE','RESET CAM','ROT/ZOOM','DEFAULT','HELP ITEM','CHAR SELECT','PREVIEW','PV WATCH']

home_desc = [
 ['リズムゲームをプレイする', 'ことができます。', '', ''],
 ['キャラクタービジュアルを', '変更することができます。', '', ''],
 ['キャラクター達が普段', '過ごしている部屋を', '見に行くことができます。', ''],
 ['モジュールやアイテムを', '購入することができます。', '', ''],
 ['プロフィールの編集や、', 'プレイ結果を確認すること', 'ができます。', ''],
 ['オリジナルのリズムゲーム', 'やPVを作成することが', 'できます。', ''],
 ['アドホック通信を使用し、', 'プロフィールデータや', 'エディットデータを交換', 'することができます。'],
 ['BGM、SEの音量や', 'オートセーブの設定などを', '変更することができます。', ''],
 ['セーブデータの', '作成・保存・削除', 'ができます', ''],
 ['ゲームを終了しタイトルに', '戻ることができます。', '', ''],
]
home_desc_en = [
 ['Play rhythm games', 'and PVs.', '', ''],
 ['Change character', 'modules and visuals.', '', ''],
 ['Visit the room where', 'the characters spend', 'their time.', ''],
 ['Buy modules and', 'items with DP.', '', ''],
 ['Edit your profile and', 'check your play', 'records.', ''],
 ['Create original', 'rhythm games', 'and PVs.', ''],
 ['Exchange profile and', 'edit data over', 'ad hoc link.', ''],
 ['Change audio offset,', 'no-fail, autosave,', 'and language settings.', ''],
 ['Save your current', 'game data to the', 'SD card.', ''],
 ['Exit HOME and', 'return to the', 'title screen.', ''],
]

onboard_title = ['前作データの引継ぎ', 'インストール機能設定', 'オートセーブ']
onboard_title_en = ['2nd Data Transfer', 'Install Data Setup', 'Autosave']
onboard_pages = [
 [ # 0: transfer page 1
  '『初音ミク -Project DIVA- 2nd』のシステムデータを',
  '『初音ミク -Project DIVA- extend』に引継ぐことができます。',
  '',
  '前作のシステムデータを引継ぐ場合は、',
  '『初音ミク -Project DIVA- extend』のシステムデータを作成する',
  '記録メディアに、あらかじめ『初音ミク -Project DIVA- 2nd』の',
  'システムデータをコピーしておいてください。',
 ],
 [ # 1: transfer page 2
  '●獲得したDIVAポイントを現在のDIVAポイントに上乗せして',
  '　引継ぐことができます。',
  '●購入済みの「モジュール」を引継ぐことができます。',
  '●購入済みの「ルーム」「ルームテーマ」「ルームアイテム」を',
  '　引継ぐことができます。',
  '　※「ルームアイテム」は現在の所持数に最大9個まで上乗せします。',
  '●各キャラクターのルームレイアウトを引継ぐことができます。',
  '　※extendで「ルームアイテム」を配置している場合は引継げません。',
  '　※「ルームテーマ」は引継げません。',
 ],
 [ # 2: transfer page 3
  '●以下のプレイレコードを引継ぐことができます。',
  '　累計DIVAポイント',
  '　総合プレゼント回数',
  '　エクストラプレイ情報',
  '　キャラクターへのプレゼント回数',
  '　フレンド情報',
  '　※現在のフレンドに追加します。最大50人まで。',
 ],
 [ # 3: transfer page 4 (load/cancel)
  '●引継ぎ特典',
  '　DIVAポイントが10000追加されます',
  '　ルームアイテム「初音ミクPOP 2nd」が追加されます',
  '',
  'Aボタンを押すと引継ぎを行います。',
  '引継ぎを行わない場合は、Bボタンを押してください。',
  '※引継ぎは後から、オプション画面で行うこともできます。',
 ],
 [ # 4: transfer not found
  '『初音ミク -Project DIVA- 2nd』の',
  'システムデータが見つかりませんでした。',
  '引継ぎを行わずに次へ進みます。',
 ],
 [ # 5: transfer cancel confirm
  '前作データの引継ぎを中止しますか？',
  'A：はい　　B：いいえ',
 ],
 [ # 6: install ask
  '本ゲームはゲームデータインストール機能に対応しています。',
  'ゲームデータインストール機能をONに設定しますか？',
  '',
  '※設定は後から『オプション』画面で変更することができます。',
  'A：はい　　B：いいえ',
 ],
 [ # 7: install not found
  'インストールデータが見つかりませんでした。',
  'ゲームデータインストール機能をOFFに設定しました。',
  '',
  '※ゲームデータインストールはタイトル画面で行うことができます。',
  '※設定は『オプション』画面で変更することができます。',
 ],
 [ # 8: autosave ask
  '本ゲームはオートセーブに対応しています。',
  'オートセーブ機能をONに設定しますか？',
  '',
  '※設定は後から『オプション』画面で変更することができます。',
  '※エディットモードはオートセーブに対応していません。',
  'A：はい　　B：いいえ',
 ],
 [ # 9: autosave create
  'オートセーブをONに設定して、“システムデータ”を作成します。',
  '',
  '“システムデータ”を作成するためには、',
  '記録メディアに544KB以上の空き容量が必要です。',
  '',
  '※オートセーブ中にはSDカードアクセスランプが',
  '点滅しますので、その間は記録メディアを抜いたり、',
  '本体の電源を切ったりしないでください。',
 ],
 [ # 10: autosave off confirm
  'システムデータを保存しないと、オートセーブ機能はONにできません。',
  'オートセーブ機能をOFFにしてゲームを進めますか？',
  '',
  'A：はい　　B：いいえ',
 ],
]
onboard_pages_en = [
 [
  'You can transfer system data from',
  '"Hatsune Miku -Project DIVA- 2nd" to',
  '"Hatsune Miku -Project DIVA- extend".',
  '',
  'Copy your 2nd system data to the media',
  'before starting the transfer.',
 ],
 [
  '* Earned DP is added to your current DP.',
  '* Purchased modules can be transferred.',
  '* Rooms, themes, and items transfer (max +9).',
  '* Character room layouts can be transferred.',
  '  * Not transferred if items are placed in extend.',
 ],
 [
  '* The following play records transfer:',
  '  Total DIVA Points',
  '  Total gifts given',
  '  Extra play info',
  '  Character gift counts',
  '  Friend list (up to 50)',
 ],
 [
  '* Transfer Bonus:',
  '  +10000 DIVA Points',
  '  Room item "Hatsune Miku POP 2nd"',
  '',
  'Press A to load, or B to skip.',
  'You can also transfer later in Options.',
 ],
 [
  'No Project DIVA 2nd system data',
  'was found on this SD card.',
  'Continuing without transfer.',
 ],
 [
  'Cancel 2nd data transfer?',
  'A: YES     B: NO',
 ],
 [
  'This game supports Game Data Install.',
  'Turn Game Data Install ON?',
  '',
  'You can change this later in Options.',
  'A: YES     B: NO',
 ],
 [
  'Install data was not found.',
  'Game Data Install has been set to OFF.',
  '',
  'This can be changed later in Options.',
 ],
 [
  'This game supports Autosave.',
  'Turn Autosave ON?',
  '',
  'You can change this later in Options.',
  'Edit mode does not use Autosave.',
  'A: YES     B: NO',
 ],
 [
  'Turning Autosave ON will create system data.',
  '',
  'At least 4KB of free SD card space is',
  'required for 3DS save data.',
  '',
  'Do not remove the SD card or power off',
  'while autosave is in progress.',
 ],
 [
  'Autosave cannot be turned ON without',
  'saving system data.',
  'Continue with Autosave OFF?',
  'A: YES     B: NO',
 ],
]
songs_en = [
 'Kocchi Muite Baby',
 'Yellow',
 'Colorful x Melody',
 'Gekishou (Miku)',
 'Meltdown',
 'Just Be Friends',
 'Shoushitsu (Miku)',
 'StargazeR',
 'Golden Holy Night',
 'Migikata no Chou',
 'Your Diva',
 'Stardust Utopia',
 'Electric Angel',
 'Time Limit',
 'melody...',
 'Iroha Uta',
 'Colorful x Sexy',
 "SPiCa -39's Edit-",
 'Luka Luka Fever',
 'Uta ni Katachi...',
 'Two-Faced Lovers',
 '*Hello, Planet.',
 'Nayuta no Kanata',
 'Kodoku no Hate',
 'Puzzle',
 'Palette',
 'Thousand Yr Solo',
 'Boukyaku Shinjuu',
 'Rasetsu to Mukuro',
 'Rolling Girl',
 'Starduster',
 'Paradichlorobenz.',
 'Tsugai Kogarashi',
 'Nekomimi Switch',
 'Sekiranun Graffiti',
 'Rin-Rin Signal',
 'Hachune Tutorial',
]
def enc_cp932(s):
 return '"'+''.join('\\%03o'%c for c in s.encode('cp932'))+'"'
def esc_ascii(s):
 return '"'+s.replace('\\','\\\\').replace('"','\\"')+'"'
with open(sys.argv[1],'w') as out:
 for key,strings in [('songs',labels),('home',home),('words',other),('onboard_title',onboard_title)]:
  print('static const char *const '+key+'[]={',file=out)
  for t in strings:
   print(enc_cp932(t)+',',file=out)
  print('};',file=out)
 for key,strings in [('songs_en',songs_en),('home_en',home_en),('words_en',words_en),('onboard_title_en',onboard_title_en)]:
  print('static const char *const '+key+'[]={',file=out)
  for t in strings:
   print(esc_ascii(t)+',',file=out)
  print('};',file=out)
 print('static const char *const home_desc[10][4]={',file=out)
 for row in home_desc:
  print('{'+','.join(enc_cp932(t) for t in row)+'},',file=out)
 print('};',file=out)
 print('static const char *const home_desc_en[10][4]={',file=out)
 for row in home_desc_en:
  print('{'+','.join(esc_ascii(t) for t in row)+'},',file=out)
 print('};',file=out)
 print('static const unsigned char onboard_page_len[11]={',file=out)
 print(','.join(str(len(p)) for p in onboard_pages)+'};',file=out)
 print('static const char *const onboard_pages[11][10]={',file=out)
 for p in onboard_pages:
  padded = p + ['']*(10-len(p))
  print('{'+','.join(enc_cp932(t) for t in padded)+'},',file=out)
 print('};',file=out)
 print('static const char *const onboard_pages_en[11][10]={',file=out)
 for p in onboard_pages_en:
  padded = p + ['']*(10-len(p))
  print('{'+','.join(esc_ascii(t) for t in padded)+'},',file=out)
 print('};',file=out)
# --- M29 authentic submenu & popup tables ---
 shop_cats = ['モジュール','ルーム','ルームアイテム','ヘルプアイテム']
 shop_cats_en = ['Modules','Rooms','Room Items','Help Items']
 shop_tabs_jp = ['ルームアイテム(床)','ルームアイテム(棚)','ルームアイテム(壁)','ヘルプアイテム',
                 'DIVAルーム','ルームテーマ',
                 '初音ミク','鏡音リン','鏡音レン','巡音ルカ','カイト','メイコ','亞北ネル','弱音ハク','咲音メイコ']
 shop_tabs_en = ['Room Item (Floor)','Room Item (Shelf)','Room Item (Wall)','Help Items',
                 'DIVA Room','Room Theme',
                 'Miku','Rin','Len','Luka','KAITO','MEIKO','Neru','Haku','Sakine']
 room_menu_jp = ['レイアウト','プレゼント','ミュージックボックス','PVギャラリー','ビジュアルライブラリ','スリープタイマー','ナビゲートタイマー','ウェイクアップタイマー']
 room_menu_en = ['Layout','Present','Music Box','PV Gallery','Visual Library','Sleep Timer','Navigate Timer','Wake-up Timer']
 rec_menu_jp = ['総合プレイ情報','楽曲プレイ情報','エクストラプレイ情報','キャラクター機嫌確認','DIVAルームイベント','プロフィール設定','フレンド']
 rec_menu_en = ['Overall Info','Song Records','Extra Records','Character Mood','DIVA Room Events','Profile','Friends']
 opt_jp = ['PV BGM','SYSTEM BGM','SE','オートセーブ','インストールデータ','追加データインポート','前作データの引継ぎ','オーディオ遅延','ノーフェイル','言語','ボタン表示']
 opt_en = ['PV BGM','SYSTEM BGM','SE','Autosave','Install Data','Import Data','2nd Transfer','Audio Offset','No Fail','Language','Note Style']
 opt_desc_jp = [
  ['ゲーム内の楽曲の','音量を変更する','ことができます。'],
  ['システムBGMの','音量を変更する','ことができます。'],
  ['ゲーム全体のSE音量を','変更することができます。',''],
  ['オートセーブの設定を','変更することができます。',''],
  ['インストールデータからの','ロードを有効にするか','設定できます。'],
  ['選択した追加データを','エクストラデータとして','インポートできます。'],
  ['前作データの引継ぎを','することができます。',''],
  ['リズムゲームの判定','タイミングを調整します。','(-150..+150 ms)'],
  ['ライフが0になっても','曲を続行します。',''],
  ['メニューの表示言語を','切り替えます。','(JP / EN)'],
 ]
 opt_desc_jp.append(['リズムゲームの','ボタン表示を変更します。','3DS / PSP'])
 opt_desc_en = [
  ['Adjust rhythm game','music volume.',''],
  ['Adjust menu/system','BGM volume.',''],
  ['Adjust sound effect','volume.',''],
  ['Toggle autosave','after songs.',''],
  ['Toggle loading from','install data.',''],
  ['Import extra DLC','data from SD card.',''],
  ['Transfer save data','from Project DIVA 2nd.',''],
  ['Adjust rhythm timing','offset (-150..+150 ms).',''],
  ['Continue song even','when life reaches 0.',''],
  ['Switch UI display','language (JP / EN).',''],
 ]
 opt_desc_en.append(['Change note icons.', 'Controls stay the same.', '3DS / PSP'])
 edit_jp = ['エディットモード','エディットプレイ','エディット鑑賞']
 edit_en = ['Edit Mode','Edit Play','Edit Watch']
 edit_desc_jp = [
  ['エディットデータの','作成、編集をすることが','できます。'],
  ['エディットデータを','プレイすることが','できます。'],
  ['エディットデータの','PVを鑑賞することが','できます。'],
 ]
 edit_desc_en = [
  ['Create and edit','custom chart data.',''],
  ['Play custom','edit chart data.',''],
  ['Watch PVs from','edit chart data.',''],
 ]
 adhoc_jp = ['エディットデータを送る','エディットデータを受け取る','プロフィール交換(送信)','プロフィール交換(受信)','ホームに戻る']
 adhoc_en = ['Send Edit Data','Receive Edit Data','Send Profile','Receive Profile','Return to Home']
 m29_jp = [
  'カテゴリー','を購入しますか？','DIVAポイントが足りません。','上限数を超えています。',
  'ショップを終了し、ホームへ戻りますか？','新しいアイテムが','購入できるようになりました。','所持数',
  'の部屋を','見に行くことが','できます。','ルームを見に行きます。',
  'ホームに戻ります。','を鑑賞します','デフォルトキャラクターを設定しました。','この設定はリズムゲームをプレイすると',
  '自動的に解除されます。','プレイレコードの確認を終了し、','ホームへ戻りますか？','プレイ時間',
  '累計DIVAポイント','プレゼント回数','リズムゲームクリア率','アイテム取得率',
  'モジュール取得率','ビジュアルライブラリ収集率','称号取得率','パーフェクト達成率',
  'ハイスコア','MAXコンボ','クリア','プレイ数',
  '追加データインポートを行います。','前作データの引継ぎを行います。','オートセーブをONに設定しました。','オートセーブ中にはSDカードアクセスランプ',
  'が点滅しますので、その間は抜いたり','本体の電源を切ったりしないでください。','システムデータがセーブされていません。','オートセーブの設定をOFFに変更します。',
  'インストールデータが見つかりませんでした。','インストールデータの設定をOFFにしました。','エディットモードに移動します。','エディットプレイに移動します。',
  'エディット鑑賞に移動します。','ショップに移動します。','プレイレコードに移動します。','アドホックに移動します。',
  'タイトル画面へ戻ります。','セーブされていないデータはすべて','消えてしまいますがよろしいですか？','セーブを実行しますか？',
  '未対応です。','DIVAルームに戻ります。','プレゼントを受け取りました。','現在データはありません。',
  '記録メディアにゲームデータの一部を','インストールして、読み込み時間を短縮します。','インストールデータをセーブするには、','記録メディアに520MB以上の空き容量が必要です。',
  '※既にインストールデータをセーブしている状態で、','Aボタンを押すと、削除後に確認を行います。','ゲームデータインストールが完了しました。','オプション画面で設定をONにしてください。',
  '3DSではSDカードから直接ロードされます。','タイマー機能は3DSでは未対応です。','ランク基準','全ノーツ',
  '－－－－－','レイアウト変更','テーマ','ルームアイテム',
  'ヘルプアイテムを選択してください。','アドホック通信は3DSでは未対応です。','楽曲',
 ]
 m29_en = [
  'Category','Buy this item?','Not enough DIVA Points.','Max owned reached.',
  'Exit Shop and return Home?','New items are now','available in the Shop.','OWNED',
  "'s room",'can be visited.','','Visit this room?',
  'Return to Home?','Watch this PV?','Default character set.','This resets automatically',
  'after playing a song.','Exit Play Records and','return to Home?','Play Time',
  'Total DP Earned','Gifts Given','Rhythm Clear Rate','Item Rate',
  'Module Rate','Visual Rate','Title Rate','Perfect Rate',
  'HIGH SCORE','MAX COMBO','CLEAR','PLAYS',
  'Start Extra Data Import?','Start 2nd Data Transfer?','Autosave turned ON.','Do not remove the SD card',
  'or turn off the power','while autosave is active.','No system data found.','Autosave forced OFF.',
  'Install data not found.','Install Data set to OFF.','Go to Edit Mode?','Go to Edit Play?',
  'Go to Edit Watch?','Go to Shop?','Go to Play Records?','Go to Ad-Hoc?',
  'Return to Title?','All unsaved data will','be lost. Continue?','Save current data?',
  'Not available.','Return to DIVA Room?','Gift received!','No data available.',
  'Game data can be installed','to speed up loading.','Requires 520MB free space','on original PSP media.',
  'On 3DS, all data streams','directly from the SD card.','Data Install complete.','Enable it in Options.',
  'Direct SD streaming active.','Timer N/A on 3DS.','RANK CUTOFF','TOTAL',
  '-----','Layout','Theme','Room Item',
  'Select a Help Item.','Ad-Hoc is unavailable on 3DS.','Song',
 ]
 for key, strings in [('shop_cats_jp', shop_cats), ('shop_tabs_jp', shop_tabs_jp),
                      ('room_menu_jp', room_menu_jp), ('rec_menu_jp', rec_menu_jp),
                      ('opt_jp', opt_jp), ('edit_jp', edit_jp), ('adhoc_jp', adhoc_jp),
                      ('m29_jp', m29_jp)]:
  print(f'static const char *const {key}[]={{', file=out)
  for t in strings:
   print(enc_cp932(t) + ',', file=out)
  print('};', file=out)
 for key, strings in [('shop_cats_en', shop_cats_en), ('shop_tabs_en', shop_tabs_en),
                      ('room_menu_en', room_menu_en), ('rec_menu_en', rec_menu_en),
                      ('opt_en', opt_en), ('edit_en', edit_en), ('adhoc_en', adhoc_en),
                      ('m29_en', m29_en)]:
  print(f'static const char *const {key}[]={{', file=out)
  for t in strings:
   print(esc_ascii(t) + ',', file=out)
  print('};', file=out)
 for key, rows, fn in [('opt_desc_jp', opt_desc_jp, enc_cp932),
                       ('opt_desc_en', opt_desc_en, esc_ascii),
                       ('edit_desc_jp', edit_desc_jp, enc_cp932),
                       ('edit_desc_en', edit_desc_en, esc_ascii)]:
  print(f'static const char *const {key}[{len(rows)}][3]={{', file=out)
  for row in rows:
   print('{' + ','.join(fn(t) for t in row) + '},', file=out)
  print('};', file=out)
