# Owner-requested engineering preview upload

The owner explicitly requested removal of the disabled VST3 preview upload. The
upload now applies only to same-repository draft PR #10 from the existing named
development branch. The artifact is short-lived (7 days), contains the verified
Windows package and accompanying exact source/asset archives and license text.
The public repository's Actions artifacts are not private downloads. No public
release or commercial license is approved by this change; the public release
job remains disabled and its existing release identity checks are unchanged.
The build, editor smoke tests, pluginval, packaging, and source archive step
must succeed before the preview upload. No source licensing terms are changed.
