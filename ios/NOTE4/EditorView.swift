import SwiftUI
import WebKit

struct EditorView: UIViewRepresentable {
    func makeCoordinator() -> Coordinator { Coordinator() }
    func makeUIView(context: Context) -> WKWebView {
        let configuration = WKWebViewConfiguration()
        configuration.userContentController.addScriptMessageHandler(context.coordinator, contentWorld: .page, name: "note4")
        let webView = WKWebView(frame: .zero, configuration: configuration)
        webView.navigationDelegate = context.coordinator
        webView.uiDelegate = context.coordinator
        webView.isOpaque = false
        if let url = Bundle.main.url(forResource: "editor", withExtension: "html") {
            context.coordinator.webView = webView
            context.coordinator.editorURL = url
            webView.loadFileURL(url, allowingReadAccessTo: url.deletingLastPathComponent())
        }
        return webView
    }
    func updateUIView(_ uiView: WKWebView, context: Context) {}
    static func dismantleUIView(_ uiView: WKWebView, coordinator: Coordinator) {
        uiView.configuration.userContentController.removeScriptMessageHandler(forName: "note4", contentWorld: .page)
    }
    @MainActor
    final class Coordinator: NSObject, WKScriptMessageHandlerWithReply, WKNavigationDelegate, WKUIDelegate {
        private let bluetooth = BluetoothTransport()
        var editorURL: URL?
        weak var webView: WKWebView?
        func userContentController(_ userContentController: WKUserContentController, didReceive message: WKScriptMessage, replyHandler: @escaping (Any?, String?) -> Void) {
            guard message.frameInfo.isMainFrame,
                  message.frameInfo.request.url?.standardizedFileURL == editorURL?.standardizedFileURL,
                  let body = message.body as? [String: Any], let kind = body["kind"] as? String else {
                replyHandler(nil, "不允许的客户端来源"); return
            }
            Task { @MainActor in
                do {
                    switch kind {
                    case "connection": replyHandler(["state": bluetooth.connectionState], nil)
                    case "scan": replyHandler(try await bluetooth.scan(), nil)
                    case "connect":
                        guard let id = body["id"] as? String else { throw TransportError.message("设备标识无效") }
                        try await bluetooth.connect(id: id); replyHandler(true, nil)
                    case "token.get":
                        replyHandler(try bluetooth.deviceID.map { try Credentials.read(device: $0) } ?? "", nil)
                    case "token.set":
                        guard let device = bluetooth.deviceID, let token = body["value"] as? String, token.count <= 256 else { throw TransportError.message("凭据无效") }
                        try Credentials.save(token, device: device); replyHandler(true, nil)
                    case "export":
                        guard let content = body["content"] as? String, content.utf8.count < 1024 * 1024,
                              let webView else { throw TransportError.message("导出文件过大") }
                        let url = FileManager.default.temporaryDirectory.appendingPathComponent("note4-cards.json")
                        try Data(content.utf8).write(to: url, options: [.atomic, .completeFileProtection])
                        let share = UIActivityViewController(activityItems: [url], applicationActivities: nil)
                        share.popoverPresentationController?.sourceView = webView
                        share.popoverPresentationController?.sourceRect = CGRect(x: webView.bounds.midX, y: webView.bounds.midY, width: 1, height: 1)
                        share.completionWithItemsHandler = { _, _, _, _ in try? FileManager.default.removeItem(at: url) }
                        var presenter = webView.window?.rootViewController
                        while let shown = presenter?.presentedViewController { presenter = shown }
                        presenter?.present(share, animated: true)
                        replyHandler(true, nil)
                    case "rpc":
                        guard let request = body["request"] as? [String: Any] else { throw TransportError.message("请求无效") }
                        replyHandler(try await bluetooth.rpc(request), nil)
                    default: replyHandler(nil, "不支持的客户端操作")
                    }
                } catch { replyHandler(nil, error.localizedDescription) }
            }
        }
        func webView(_ webView: WKWebView, decidePolicyFor navigationAction: WKNavigationAction, decisionHandler: @escaping (WKNavigationActionPolicy) -> Void) {
            guard let url = navigationAction.request.url, url.standardizedFileURL == editorURL?.standardizedFileURL else {
                decisionHandler(.cancel); return
            }
            decisionHandler(.allow)
        }
        private func present(_ alert: UIAlertController, webView: WKWebView) {
            var presenter = webView.window?.rootViewController
            while let shown = presenter?.presentedViewController { presenter = shown }
            presenter?.present(alert, animated: true)
        }
        func webView(_ webView: WKWebView, runJavaScriptConfirmPanelWithMessage message: String, initiatedByFrame frame: WKFrameInfo, completionHandler: @escaping (Bool) -> Void) {
            let alert = UIAlertController(title: "NOTE4", message: message, preferredStyle: .alert)
            alert.addAction(UIAlertAction(title: "取消", style: .cancel) { _ in completionHandler(false) })
            alert.addAction(UIAlertAction(title: "确认", style: .default) { _ in completionHandler(true) })
            present(alert, webView: webView)
        }
        func webView(_ webView: WKWebView, runJavaScriptTextInputPanelWithPrompt prompt: String, defaultText: String?, initiatedByFrame frame: WKFrameInfo, completionHandler: @escaping (String?) -> Void) {
            let alert = UIAlertController(title: "NOTE4", message: prompt, preferredStyle: .alert)
            alert.addTextField { field in field.text = defaultText; field.isSecureTextEntry = prompt.contains("密码"); field.autocorrectionType = .no }
            alert.addAction(UIAlertAction(title: "取消", style: .cancel) { _ in completionHandler(nil) })
            alert.addAction(UIAlertAction(title: "确定", style: .default) { _ in completionHandler(alert.textFields?.first?.text) })
            present(alert, webView: webView)
        }
    }
}
