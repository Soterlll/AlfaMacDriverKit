## Summary

Describe the problem, the implemented change, and the intentionally unchanged
scope.

## Verification

- [ ] `make test`
- [ ] `make sanitize`
- [ ] `make verify-public-tree`
- [ ] Unsigned Xcode build completed when application or DriverKit code changed
- [ ] Hardware testing is either documented or explicitly not claimed

## Safety and compatibility

- [ ] Existing `IOUserClient` selectors remain compatible, or the versioned
      contract change is documented and tested
- [ ] No firmware, credentials, signing assets, packet captures, private device
      identifiers, or absolute home paths are included
- [ ] No automatic firmware, radio, monitor, channel, scan, or connection action
      was added at application launch
- [ ] Radio behavior was tested only in an owned or explicitly authorized
      environment

## Documentation

- [ ] Public comments, UI strings, tests, and documentation are in English
- [ ] Status and roadmap documents reflect the actual implementation state
