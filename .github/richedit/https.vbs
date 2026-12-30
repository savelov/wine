' Run with cscript. Fails if Wine was built without GnuTLS or can't find it.
Set http = CreateObject("WinHttp.WinHttpRequest.5.1")
http.Open "GET", "https://github.com/robots.txt", False
http.Send
WScript.Echo "HTTPS status " & http.Status & ", " & Len(http.ResponseText) & " characters"
