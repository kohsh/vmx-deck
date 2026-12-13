# Embr: reusable embedded building blocks, free of any one product or board.
# Products (such as the VMX Deck's bootloader in src/bootloader/) build on it;
# nothing here links a product's target.
#
# - boot: a signed single-slot USB bootloader and its host tools

add_subdirectory(boot)
