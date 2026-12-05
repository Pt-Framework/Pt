---
description: "HTTP Servers, Services and Request Validation"
---

- HTTP servers group, listen, mapping, request validation, responders and authorization:
  `include/Pt/Http/Api-Servers.h`
- Create HTTP servers, listen on endpoints, configure timeouts, HTTPS and threading:
  `include/Pt/Http/Server.h`
- Handle request lifecycles, read request bodies and send replies:
  `include/Pt/Http/Responder.h`
- Implement services that create and destroy request responders:
  `include/Pt/Http/Service.h`
- Route requests to services, map request types, construct immutable
  validator lists from iterator ranges and attach authorizers:
  `include/Pt/Http/Servlet.h`
- Implement synchronous request checks before authorization and responder creation:
  `include/Pt/Http/Validator.h`
- Validate Same-Origin matching, Origin allowlists, required headers and malformed Origin fields:
  `include/Pt/Http/OriginValidator.h`
- Authorize HTTP server replies with an asynchronous lifecycle:
  `include/Pt/Http/Authorizer.h`
