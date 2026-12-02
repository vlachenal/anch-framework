set_property(DIRECTORY PROPERTY LABELS crypto)

anch_add_example(crypto SOURCES crypto.cpp LIBS anch::crypto RUN)
anch_add_example(crypto-api SOURCES api.cpp LIBS anch::crypto RUN)
if(ANCH_CRYPTO_EXPERIMENTAL_ENABLED)
  anch_add_example(crypto-experimental SOURCES experimental.cpp LIBS anch::crypto-experimental RUN)
endif()
