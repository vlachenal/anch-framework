set_property(DIRECTORY PROPERTY LABELS crypto)

anch_add_example(crypto-base64 SOURCES base64.cpp LIBS anch::crypto anch::uuid RUN)
anch_add_example(crypto-api SOURCES api.cpp LIBS anch::crypto RUN)
if(ANCH_CRYPTO_EXPERIMENTAL_ENABLED)
  anch_add_example(crypto-experimental SOURCES experimental.cpp LIBS anch::crypto-experimental RUN)
  anch_add_example(crypto-historical SOURCES historical.cpp LIBS anch::crypto-experimental RUN)
endif()
