build_lib_example(
  NAME aodv-example
  SOURCE_FILES aodv-example.cc
  LIBRARIES_TO_LINK
    ${libwifi}
    ${libinternet}
    ${libaodv}
    ${libinternet-apps}
)



build_lib_example(
  NAME spectrum-aodv-example
  SOURCE_FILES spectrum-aodv-example.cc
  LIBRARIES_TO_LINK
    ${libwifi}
    ${libinternet}
    ${libaodv}
    ${libinternet-apps}
    ${libnetanim}
)

build_lib_example(
  NAME spectrum-aodv-experiment
  SOURCE_FILES spectrum-aodv-experiment.cc
  LIBRARIES_TO_LINK
    ${libpoint-to-point}
    ${libinternet}
    ${libaodv}
    ${libinternet-apps}
)
