#pragma once

struct ImFont;

/// <summary>
/// 終了の確認ダイアログ
/// ESCやウィンドウの×で、すぐに終了せずに「終了しますか？」と聞く
/// (編集はファイルに書き出すまで保存されないので、押し間違いで消えないようにするため)
/// </summary>
class QuitConfirmDialog
{
public:
	//ダイアログを開く(次のDrawで表示される。すでに開いていれば何もしない)
	void Open(void) { requestOpen_ = true; }

	/// <summary>
	/// ダイアログを描画する(開いていなければ何もしない)
	/// Enter・Quitボタン:終了する  Esc・Cancelボタン:閉じる
	/// </summary>
	/// <param name="japaneseFont">日本語のフォント(nullptrなら英語で表示する)</param>
	/// <returns>「終了する」が選ばれたらtrue</returns>
	bool Draw(ImFont* japaneseFont);

private:
	bool requestOpen_ = false;	//次のDrawで開くか
};
