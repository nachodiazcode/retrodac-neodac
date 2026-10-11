import Foundation
import MusicKit
import AppKit

private func describe(_ status: MusicAuthorization.Status) -> String {
    switch status {
    case .authorized: return "autorizado"
    case .denied: return "denegado por el usuario"
    case .restricted: return "restringido en este dispositivo"
    case .notDetermined: return "sin autorización"
    @unknown default: return "desconocido"
    }
}

@_cdecl("musickit_status")
public func musickit_status() -> UnsafeMutablePointer<CChar>? {
    return strdup("Apple Music (MusicKit): autorización \(describe(MusicAuthorization.currentStatus))")
}

@_cdecl("musickit_connect")
public func musickit_connect() -> UnsafeMutablePointer<CChar>? {
    let semaphore = DispatchSemaphore(value: 0)
    var message = "Apple Music: sin respuesta del sistema"
    Task {
        let status = await MusicAuthorization.request()
        switch status {
        case .authorized: message = "Apple Music autorizado. MusicKit no entrega PCM del catálogo a este motor ni promete salida exclusiva."
        case .denied: message = "Acceso a Apple Music denegado por el usuario."
        case .restricted: message = "Apple Music restringido; requiere cuenta y suscripción activas."
        case .notDetermined: message = "Apple Music sin autorización."
        @unknown default: message = "Estado de Apple Music desconocido."
        }
        semaphore.signal()
    }
    _ = semaphore.wait(timeout: .now() + 60)
    return strdup(message)
}

@_cdecl("musickit_open")
public func musickit_open() -> UnsafeMutablePointer<CChar>? {
    guard let url = URL(string: "music://") else { return strdup("No se pudo abrir Apple Music.") }
    let semaphore = DispatchSemaphore(value: 0)
    var opened = false
    DispatchQueue.main.async {
        opened = NSWorkspace.shared.open(url)
        semaphore.signal()
    }
    _ = semaphore.wait(timeout: .now() + 10)
    return strdup(opened ? "Se abrió la app Apple Music. La reproducción ocurre dentro de Apple Music, no en este motor." : "No se pudo abrir Apple Music.")
}

@_cdecl("musickit_free")
public func musickit_free(_ text: UnsafeMutablePointer<CChar>?) {
    if let text { free(text) }
}
