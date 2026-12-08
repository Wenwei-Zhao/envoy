Added a bypass to the :ref:`transcoder AI filter <config_http_ai_filters_transcoder>` (alpha) for a
``GEMINI_INTERACTIONS`` request whose backend speaks ``GEMINI_INTERACTIONS`` too. The request and its response are
forwarded untranslated, where the request was rejected before, and ``envoy.ai.model.resolved`` replaces the
``model`` the request body names.
