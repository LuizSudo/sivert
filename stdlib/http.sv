// Sivert Standard Library - HTTP Module
import core::*
import collections::*
import io::*

enum HttpMethod {
    GET,
    POST,
    PUT,
    DELETE,
    PATCH,
    HEAD,
    OPTIONS
}

struct HttpRequest {
    method: HttpMethod,
    url: string,
    headers: HashMap<string, string>,
    body: Option<Vec<u8>>
}

struct HttpResponse {
    status: int,
    headers: HashMap<string, string>,
    body: Vec<u8>
}

struct HttpServer {
    listener: long
}

impl HttpRequest {
    function new(method: HttpMethod, url: string) -> HttpRequest {
        HttpRequest {
            method,
            url,
            headers: HashMap::new(),
            body: None
        }
    }
    
    function header(&mut self, key: string, value: string) -> &mut Self {
        self.headers.insert(key, value)
        self
    }
    
    function body(&mut self, data: Vec<u8>) -> &mut Self {
        self.body = Some(data)
        self
    }
    
    function send(&self) -> IOResult<HttpResponse> {
        @intrinsic("http_send")
    }
}

impl HttpResponse {
    function text(&self) -> Result<string, string> {
        String::from_utf8(self.body.clone())
    }
    
    function is_success(&self) -> bool {
        self.status >= 200 && self.status < 300
    }
}

impl HttpServer {
    function bind(port: int) -> Result<HttpServer, string> {
        let listener: long = tcp_listen(port)
        if listener < 0 {
            return Err("tcp_listen failed")
        }
        Ok(HttpServer { listener })
    }

    function accept(&self) -> Result<long, string> {
        let client: long = tcp_accept(self.listener)
        if client < 0 {
            return Err("tcp_accept failed")
        }
        Ok(client)
    }

    function close(&mut self) -> void {
        tcp_close(self.listener)
        self.listener = -1
    }
}

function respond_html(client: long, html: string) -> Result<void, string> {
    let resp = "HTTP/1.0 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\n\r\n" + html
    let ok = tcp_write_string(client, resp)
    tcp_close(client)
    if ok < 0 {
        return Err("tcp_write_string failed")
    }
    Ok(())
}

function serve_once(port: int, html: string) -> Result<void, string> {
    let mut server = HttpServer::bind(port)?
    let client = server.accept()?
    let r = respond_html(client, html)
    server.close()
    r
}

function get(url: string) -> IOResult<HttpResponse> {
    HttpRequest::new(HttpMethod::GET, url).send()
}

function post(url: string, body: Vec<u8>) -> IOResult<HttpResponse> {
    HttpRequest::new(HttpMethod::POST, url)
        .body(body)
        .send()
}

export *
