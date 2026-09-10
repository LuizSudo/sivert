
function main() -> int {
    let listener: long = tcp_listen(8080)
    if listener < 0 {
        println("tcp_listen failed")
        return 1
    }

    println("Listening on http://0.0.0.0:8080")

    let client: long = tcp_accept(listener)
    if client < 0 {
        println("tcp_accept failed")
        tcp_close(listener)
        return 1
    }

    let html = "<!doctype html><html><head><meta charset=\"utf-8\"><title>Sivert</title></head><body><h1>Hello, World!</h1><p>Server from Sivert.</p></body></html>\n"
    let resp = "HTTP/1.0 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\n\r\n" + html
    tcp_write_string(client, resp)

    tcp_close(client)
    tcp_close(listener)
    return 0
}
